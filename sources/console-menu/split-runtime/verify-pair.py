"""Check a completed paired-NRO host run for overlapping visual progress."""
import argparse
import hashlib
import json
from pathlib import Path


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def progress(result):
    require(result["scope"] == "linux-qemu-single-host-process-two-nro-guests"
            and result["consoleExecuted"] is False, "wrong host test")
    for key in ("realNro", "bothRunning", "independentFrameProducers", "bothFrames",
                "separateCoreOwnerThreads", "rendererEnabled", "normalShutdownCompleted",
                "coreOwnersJoined", "frameTargetReached"):
        require(result[key] is True, key)
    require(result["cpuStopped"] is False and result["windowError"] == [None, None]
            and not result.get("stopReasons"), "guest stop")
    require(result["noFrameByDeadline"] == result["endedBeforeFrame"] == [False, False],
            "early termination")
    target = result["frameTarget"]
    require(type(target) is int and 2 <= target <= 120, "request at least two frames")
    rows = []
    for key in ("readbacks", "afterBothFrames", "changedFrames", "firstFrameMs"):
        row = result[key]
        require(isinstance(row, list) and len(row) == 2 and
                all(type(n) is int and n >= 0 for n in row), key)
        rows.append(row)
    proof = []
    for side, (total, later, changed, first) in zip(("left", "right"), zip(*rows)):
        require(total >= target and target-1 <= later < total and changed < total,
                side + " inconsistent frame counts")
        # The first frame cannot be a change. At most total-later-1 changes
        # can precede the other pane, even when the two start far apart.
        minimum = changed - (total - later - 1)
        require(minimum > 0, side + " no proven image change during overlap")
        proof.append(dict(pane=side, frames=total, firstMs=first, afterBoth=later,
                          minimumChangesDuringOverlap=minimum))
    return proof


def verify(folder, apps):
    report = json.loads((folder / "report.json").read_text())
    result = json.loads((folder / "runtime/result.json").read_text())
    require(report["inputsStable"] is True and report["exitCode"] == 0 and
            report["timedOut"] is False and not report["terminationActions"] and
            report["supervisorInterruptSignal"] is None and report["result"] == result,
            "incomplete run or supervisor failure")
    build_file = Path(report["buildReport"])
    build = json.loads(build_file.read_text())
    require(build["built"] is True and build["elfSha256"] == report["elfSha256"],
            "build mismatch")
    require(len(build["guestInputs"]) == len(apps) == 2, "expected two applications")
    proof = progress(result)
    for item, app in zip(proof, apps):
        copy = build_file.parent / ("app-" + item["pane"] + ".nro")
        expected = build["guestInputs"][str(copy)]
        for path in (copy, app):
            with path.open("rb") as stream:
                require(hashlib.file_digest(stream, "sha256").hexdigest() == expected,
                        item["pane"] + " NRO mismatch")
        item["sha256"] = expected
    return {"scope": "local visual progress and shutdown only", "panes": proof}


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("folder", type=Path)
    p.add_argument("apps", type=Path, nargs=2)
    args = p.parse_args()
    try:
        print(json.dumps(verify(args.folder, args.apps), indent=2))
    except (OSError, KeyError, TypeError, ValueError) as exc:
        p.exit(1, "Pair unconfirmed: " + str(exc) + "\n")
