"""Validate short actions, releases and focus switching in a live launcher test."""
import argparse
import json
from pathlib import Path
import re
import runpy

verify = runpy.run_path(str(Path(__file__).with_name("verify-live.py")))["verify"]


def check(run, apps):
    proof = verify(run, apps, fixtures=True)
    log = (run / "runtime/user/log/citron_log.txt").read_text(errors="replace")
    trace = (run / "stderr.log").read_text(errors="replace")
    pattern = r"OutputDebugString: Controller pane=(\d+) taps=(\d+) releases=(\d+) other=(\d+)$"
    reports = sorted(re.findall(pattern, log, re.MULTILINE))
    if reports != [(str(i), "3", "3", "0") for i in (1, 2)]:
        raise ValueError(f"wrong or missing guest controller counts: {reports}")
    if len(re.findall(r"^controller test start \d+$", trace, re.MULTILINE)) != 1:
        raise ValueError("missing or duplicate launcher schedule")
    proof.update(scope="Linux/QEMU controller test with synthetic NROs",
                 paneCounts=reports,
                 deferredReceipts=trace.count("split-virtual-pad receipt deferred=1"))
    return proof


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("run", type=Path)
    cli.add_argument("apps", type=Path, nargs=2)
    opts = cli.parse_args()
    try:
        print(json.dumps(check(opts.run, opts.apps), indent=2))
    except (OSError, ValueError, TypeError, KeyError) as exc:
        cli.exit(1, f"Controller run unconfirmed: {exc}\n")
