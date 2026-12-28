"""Summarize host controller receipt timing without recording host identifiers."""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re


def report(log, *, focus_pair=False):
    events = defaultdict(list)
    pattern = re.compile(r"split-pad-(publish|read) owner=(\w+) ms=(\d+) poll=(\d+) "
                         r"(?:raw=(\d+) )?buttons=(\d+) (?:pending=(\d+) )?"
                         r"released=([01])(?: route=([a-f0-9]+))?")
    ack = re.compile(r"split-virtual-pad receipt deferred=([01])")
    candidate = None
    for line in log.replace(r"\n", "\n").splitlines():
        confirmed = ack.search(line)
        if confirmed:
            if candidate is None or candidate["released"] != bool(int(confirmed[1])):
                raise ValueError("receipt has no matching pending read")
            candidate["confirmed"] = True
            candidate = None
            continue
        match = pattern.search(line)
        if not match:
            continue
        kind, owner, ms, poll, raw, buttons, pending, released, route = match.groups()
        events[owner].append(dict(kind=kind, ms=int(ms), poll=int(poll), confirmed=False,
                                  raw=int(raw or 0), buttons=int(buttons),
                                  pending=int(pending or 0), released=bool(int(released)),
                                  route=int(route or '0', 16)))
        # Reading a previous ring entry does not acknowledge the newest
        # input. Only the pending read followed by a runtime receipt counts.
        if kind == "read" and int(pending):
            candidate = events[owner][-1]
    if len(events) != 2:
        raise ValueError("expected exactly two traced controller owners")
    rows = []
    schedules = []
    for seq in events.values():
        schedule = []
        schedules.append(schedule)
        times = [item["ms"] for item in seq]
        if times != sorted(times):
            raise ValueError("owner clock moved backwards")
        previous = 0
        for i, start in enumerate(seq):
            if start["kind"] != "publish":
                continue
            # A frame publication can repeat a held physical button.
            old, previous = previous, start["raw"]
            if not previous or old == previous:
                continue
            if not start["route"] & (1 << 31):
                raise ValueError("physical input routed to an inactive pane")
            button = start["raw"]
            schedule.append(button)
            following = seq[i+1:]
            end = next((j for j, e in enumerate(following)
                        if e["kind"] == "publish" and e["buttons"] != button), None)
            held = following if end is None else following[:end]
            def relative(e):
                return None if e is None else e["ms"] - start["ms"]
            def first(items, kind):
                return next((e for e in items if e["kind"] == kind), None)
            receipt = next((e for e in held if e["pending"] == button and e["confirmed"]), None)
            rows.append(dict(button=button, publicationPoll=start["poll"],
                             priorReadMs=relative(first(reversed(seq[:i]), "read")),
                             firstReadMs=relative(first(following, "read")),
                             visibleMs=relative(None if end is None else following[end]),
                             receivedMs=relative(receipt),
                             deferred=bool(receipt and receipt["released"])))
    # A recent field can belong to an older entry of the virtual controller.
    # Confirm that the runtime acknowledged exactly these pending reads.
    rows.sort(key=lambda row: row["publicationPoll"])
    receipts = [int(x) for x in re.findall(r"split-virtual-pad receipt deferred=([01])", log)]
    if receipts != [int(row["deferred"]) for row in rows if row["receivedMs"] is not None]:
        raise ValueError("pending reads and delivery receipts disagree")
    if focus_pair:
        if sorted(schedules) != [[1], [4]] or [row["button"] for row in rows] != [1, 4]:
            raise ValueError("expected A then X on distinct controller owners")
        if any(row["receivedMs"] is None for row in rows):
            raise ValueError("missing confirmed A or X receipt")
    return rows


def check_response(run):
    """Check changes away from the clock and borders of each captured pane."""
    rt = run / "runtime"
    width, height = 320, 180
    stride = width * 4
    for side in ("left", "right"):
        before, after = [(rt / f"{side}-{phase}.bgra").read_bytes()
                         for phase in ("before", "after")]
        if len(before) != stride * height or len(after) != stride * height:
            raise ValueError(f"{side} missing complete before and after images")
        body = slice(22 * stride, 166 * stride)
        changed = sum(x != y for x, y in zip(before[body], after[body]))
        if changed <= 180:
            raise ValueError(f"{side} no substantial change in the menu body")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    checks = parser.add_mutually_exclusive_group()
    checks.add_argument("--focus-pair", action="store_true",
                        help="Require A then X, each acknowledged by a different guest")
    checks.add_argument("--slow-right", action="store_true",
                        help="Require three slow right-pane taps and three left-pane taps")
    parser.add_argument("--check-response", action="store_true",
                        help="Require changed menu bodies in the Cheese / OunceShell focus probe")
    args = parser.parse_args()
    if args.check_response and not args.focus_pair:
        parser.error("--check-response requires --focus-pair")
    try:
        rows = report((args.run / "stderr.log").read_text(errors="replace"),
                      focus_pair=args.focus_pair)
        if args.check_response:
            check_response(args.run)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    print(json.dumps(rows, indent=2))
    if args.slow_right:
        if [r["button"] for r in rows] != [1, 1, 1, 4, 4, 4]:
            parser.error("wrong controller schedule")
        if any(r["receivedMs"] is None for r in rows):
            parser.error("a guest missed a tap")
        if any(not r["deferred"] or r["receivedMs"] < 300 for r in rows[:3]):
            parser.error("slow pane did not exercise the extended deadline")
