# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate a Linux-only negative test separately from a two-app success."""
import argparse
import json
from pathlib import Path


def verify(folder):
    result = json.loads((folder / "runtime/result.json").read_text())
    report = json.loads((folder / "report.json").read_text())
    if (result.get("scope") != "linux-qemu-single-host-process-two-nro-guests"
            or result["consoleExecuted"] is not False or report["result"] != result
            or report["normalClosure"] is not True or report["exitCode"] != 0
            or report["timedOut"] is not False or report["terminationActions"]
            or report["supervisorInterruptSignal"] is not None):
        raise ValueError("Missing normal host exit")
    if (result["normalShutdownCompleted"] is not True
            or result["coreOwnersJoined"] is not True):
        raise ValueError("Incomplete teardown")
    if (result["cpuStopped"] is not True
            or result["stopReasons"] != ["guest-read-permission"]
            or result["unsupportedWords"] != [0xf9400000]
            or result["endedBeforeFrame"] != [True, False]
            or result["windowError"] != ["Guest CPU stopped while rendering", None]):
        raise ValueError("Expected one failing read on the left and no retry")
    left, right = result["readbacks"]
    if left != 0 or right < 2:
        raise ValueError("Expected frames only on the right")
    return {"singleReadFault": True, "peerFrames": right, "joined": True}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    try:
        print(json.dumps(verify(parser.parse_args().folder)))
    except (OSError, KeyError, TypeError, ValueError) as exc:
        parser.error(str(exc))
