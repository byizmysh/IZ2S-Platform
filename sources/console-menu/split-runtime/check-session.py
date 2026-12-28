"""Summarize the latest Split run in an IZ2S lifecycle log, without assuming success."""
import argparse
import json
from pathlib import Path
import re

# The Switch 2 libounce counter is 32 ns per tick.
ROW = re.compile(r"build=IZ2S-Split-Close-Focus tick=(\d{1,20}) phase=split-([\w-]+) "
                 r"app=(.{0,48}) panes=([0-3]) rc=([a-fA-F\d]{8}) frames=(\d{1,20})")
PREFIX = "build=IZ2S-Split-Close-Focus "


def latest(lines):
    session = []
    for line in lines:
        if not line.startswith(PREFIX):
            continue
        if " phase=split-begin " in line:
            session.clear()
        if not session and " phase=split-begin " not in line:
            continue
        session.append(line)
    if not session:
        raise ValueError("No Split start in the supplied log")
    events = []
    for line in session:
        row = ROW.fullmatch(line.rstrip("\r\n"))
        if not row:
            raise ValueError("Incomplete Split record")
        tick, phase, app, pane, code, frames = row.groups()
        events.append((int(tick), phase, app, int(pane), int(code, 16), int(frames)))
    if events[0][1:4] != ("begin", "", 3):
        raise ValueError("Invalid Split start")
    return events


def summarize(lines):
    events = latest(lines)
    start = events[0][0]
    panes = {1: {}, 2: {}}
    first = {}
    running = {}
    pair = end = None
    failures = []
    for tick, phase, app, pane, code, frames in events:
        if tick < start or end is not None:
            raise ValueError("Inconsistent session boundary")
        ms = (tick - start) / 31250
        if code and phase != "retry-placement":
            failures.append(dict(phase=phase, pane=pane, code=f"{code:08x}"))
        if phase == "nro-pair-live":
            if len(first) != 2 and any("nro-prepared" not in s for s in panes.values()):
                raise ValueError("Expected two NROs, found a mixed or incomplete session")
            if (pane != 3 or len(first) != 2 or pair is not None or not frames
                    or any("closed" in s for s in panes.values()) or tick < max(first.values())):
                raise ValueError("Joint presentation without two first frames")
            pair = dict(ms=ms, frame=frames)
        elif phase == "return":
            if pane or any(s.get("closed", 0) > ms for s in panes.values()):
                raise ValueError("Invalid return")
            end = ms
        elif phase in ("nro-prepared", "runtime-started", "first-frame", "nro-refresh", "closed"):
            if pane not in panes or phase in panes[pane] or "closed" in panes[pane]:
                raise ValueError("Invalid or duplicate pane milestone")
            state = panes[pane]
            if phase == "nro-prepared":
                state["id"] = app
            elif ("id" in state and app != state["id"]) or (phase != "closed" and "id" not in state):
                raise ValueError("Mismatched application")
            if phase == "runtime-started":
                # A frame may be published after the phase read in the same poll.
                # Keep the observed ordering and leave startupMs unknown in that case.
                running[pane] = tick
            elif phase == "first-frame":
                first[pane] = tick
                state["startupMs"] = None
                if pane in running:
                    if tick < running[pane]:
                        raise ValueError("First frame before startup")
                    state["startupMs"] = (tick - running[pane]) / 31250
            elif phase == "nro-refresh":
                if pair is None or frames <= pair["frame"] or ms < pair["ms"]:
                    raise ValueError("Refresh outside joint presentation")
            if phase == "closed" and "nro-refresh" in state and ms < state["nro-refresh"]:
                raise ValueError("Close before refresh")
            state[phase] = ms
    confirmed = (not failures and end is not None and pair is not None and
                 all("closed" in s and "nro-refresh" in s for s in panes.values()))
    return dict(scope="Logged uploads and shutdown only. Pixel changes and input unverified.",
                leftMs=panes[1], rightMs=panes[2], joint=pair, returnMs=end,
                failures=failures, refreshedAndClosed=confirmed)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    previous = args.log.with_name(args.log.name + ".previous")
    try:
        lines = args.log.read_text(errors="replace").splitlines()
        if not any(line.startswith(PREFIX) for line in lines):
            raise ValueError("No Split records in the current log")
        if previous.is_file():
            lines = previous.read_text(errors="replace").splitlines() + lines
        report = summarize(lines)
    except (ValueError, OSError) as exc:
        parser.error(str(exc))
    print(json.dumps(report, indent=2))
    raise SystemExit(0 if report["refreshedAndClosed"] else 1)
