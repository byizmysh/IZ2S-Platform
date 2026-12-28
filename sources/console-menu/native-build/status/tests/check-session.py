"""Check the launcher lifecycle report against truncated and interleaved logs."""
from pathlib import Path
from runpy import run_path

check = run_path(str(Path(__file__).resolve().parents[3] / "split-runtime/check-session.py"))["summarize"]


def event(phase, pane, ms, code=0):
    app = {1: "First app", 2: "Second"}.get(pane, "")
    return (f"build=IZ2S-Split-Close-Focus tick={ms*31250} phase=split-{phase} "
            f"app={app} panes={pane} rc={code:08x} frames={ms}")


events = [event("begin", 3, 10), event("nro-prepared", 1, 11), event("nro-prepared", 2, 12),
          event("runtime-started", 2, 30), event("runtime-started", 1, 50),
          event("first-frame", 1, 800), event("first-frame", 2, 900),
          event("nro-pair-live", 3, 901), event("nro-refresh", 2, 912),
          event("nro-refresh", 1, 930), event("closed", 1, 1000),
          event("closed", 2, 1001), event("return", 0, 1010)]
report = check(["unrelated"] + events)
assert report["refreshedAndClosed"] and report["leftMs"]["startupMs"] == 750
assert report["rightMs"]["startupMs"] == 870 and report["joint"]["ms"] == 891
late = check(events[:4] + [events[5], event("runtime-started", 1, 810)] + events[6:])
assert late["refreshedAndClosed"] and late["leftMs"]["startupMs"] is None
for n in range(1, len(events)):
    assert not check(events + events[:n])["refreshedAndClosed"]
for n in (8, 9, 10, 11):
    assert not check(events[:n] + events[n+1:])["refreshedAndClosed"]
failure = check(events[:6] + [event("frame-timeout", 2, 30030, 0xe963)])
assert not failure["refreshedAndClosed"] and failure["failures"][0]["pane"] == 2
for invalid in ([], events[1:], events[:7] + events[8:], events[:5] + events[6:],
                events[:9] + events[8:], events + [events[-1]], events + [events[1][:49]],
                events[:10] + [events[10].replace("First app", "Wrong")] + events[11:]):
    try:
        check(invalid)
    except ValueError:
        continue
    raise AssertionError(invalid)
print("PASS: Split session milestones, independent timings, failures, truncation and rotation boundaries")
