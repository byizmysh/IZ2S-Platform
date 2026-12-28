"""Regression checks for the local two-NRO visual evidence gate."""
from itertools import product
from pathlib import Path
import runpy

progress = runpy.run_path(str(Path(__file__).resolve().parents[3] /
                              "split-runtime/verify-pair.py"))["progress"]
sample = dict(scope="linux-qemu-single-host-process-two-nro-guests",
              consoleExecuted=False, bothRunning=True, bothFrames=True,
              realNro=True, rendererEnabled=True, separateCoreOwnerThreads=True,
              independentFrameProducers=True, frameTargetReached=True,
              normalShutdownCompleted=True, coreOwnersJoined=True,
              cpuStopped=False, endedBeforeFrame=[False, False],
              noFrameByDeadline=[False, False], windowError=[None, None],
              readbacks=[2, 4], firstFrameMs=[3000, 1000], frameTarget=2,
              afterBothFrames=[1, 2], changedFrames=[1, 2])


def rejects(**updates):
    try:
        progress(dict(sample, **updates))
    except ValueError:
        return
    raise AssertionError(updates)


assert [p["minimumChangesDuringOverlap"] for p in progress(sample)] == [1, 1]
rejects(coreOwnersJoined=False)
rejects(cpuStopped=True)
rejects(windowError=["stopped", None])
rejects(afterBothFrames=[1, 0])
rejects(readbacks=[1, 4])
rejects(changedFrames=[1, 1])
rejects(changedFrames=[0, 2])
rejects(changedFrames=[True, 2])
rejects(frameTarget=1)
# Enumerate all placements of frame changes around the overlap boundary.
for length in range(2, 9):
    for after in range(1, length):
        minimum = {}
        for changes in product((0, 1), repeat=length-1):
            count = sum(changes)
            minimum[count] = min(minimum.get(count, length), sum(changes[-after:]))
        for count, actual in minimum.items():
            values = dict(sample, readbacks=[2, length], afterBothFrames=[1, after],
                          changedFrames=[1, count])
            if actual:
                assert progress(values)[1]["minimumChangesDuringOverlap"] == actual
            else:
                rejects(**values)
print("PASS: independent visual changes during overlap, stalled panes and cleanup")
