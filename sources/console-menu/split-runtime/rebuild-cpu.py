"""Refresh the Split CPU in a matching native portable core inventory."""
import argparse
import hashlib
import json
from pathlib import Path
import shlex
import subprocess
from time import monotonic


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("label")
parser.add_argument("--libraries", type=Path, required=True)
args = parser.parse_args()
if not args.label or Path(args.label).name != args.label:
    parser.error("Expected a new build label")
root = Path.cwd()
source = args.libraries.resolve()
report = json.loads(source.read_text())
cpu, = (unit for unit in report["compiled"].values()
        if unit["source"].endswith("/arm_vixl.cpp"))
core = report["archives"]["libcore.a"]
if not report["complete"] or any(digest(u[k]) != u["sha256"]
                                 for u, k in [(core, "path"), (cpu, "object")]):
    raise SystemExit("Original CPU or core archive does not match the input report")
out = root / "build" / ("native-portable-" + args.label)
out.mkdir()
obj = out / "split-cpu.o"
deps = out / "split-cpu.d"
cmd = cpu["command"].copy()
cmd.append("-DNS1_SPLIT_TERMINAL_FAULTS")
cmd[cmd.index("-o") + 1] = str(obj)
cmd[cmd.index("-MF") + 1] = str(deps)
start = monotonic()
subprocess.run(cmd, check=True)
dependencies = shlex.split(deps.read_text().split(":", 1)[1].replace("\\\n", " "))
for name in ("split_zero.hpp", "split_scalar.hpp", "split_fill.hpp", "split_branch.hpp", "split_copy.hpp", "split_half.hpp"):
    if not any(Path(path).name == name for path in dependencies):
        raise SystemExit("Missing Split dependency " + name)
members = core["orderedMembers"]
members[members.index(cpu["object"])] = str(obj)
cpu.update(sourceSha256=digest(cpu["source"]), sha256=digest(obj),
           object=str(obj), command=cmd, seconds=monotonic() - start,
           dependencies={path: digest(path) for path in dependencies})
ar = root / "dependencies/hblauncher/musl-toolchain/bin/aarch64-linux-musl-ar"
archive = out / "libcore.a"
subprocess.run([str(ar), "rcsDT", archive, *members], check=True)
core.update(path=str(archive), sha256=digest(archive))
report["verifiedParentReport"] = dict(path=str(source), sha256=digest(source))
(out / "report.json").write_text(json.dumps(report, indent=2) + "\n")
