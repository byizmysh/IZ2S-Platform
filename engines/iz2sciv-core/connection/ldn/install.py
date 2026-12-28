"""Run the stock six-program TCP installer on the current authenticated LDN."""

from functools import partial
import ipaddress
from pathlib import Path
import subprocess
import sys

import trio

transfer_active = False

INSTALLED = "Installed. Restart the game, then open Load Game menu."


def command(args, host_ip, local_ip):
    # Both addresses come directly from the still-open authenticated LDN.
    for value in (host_ip, local_ip):
        if not ipaddress.IPv4Address(value).is_link_local:
            raise ValueError("The installer requires authenticated LDN link-local addresses")
    paths = [args.installer_node, args.installer_script,
             args.installer_bootstrap, args.installer_template]
    for value in paths:
        if not Path(value).is_absolute() or not Path(value).is_file():
            raise ValueError("Installer input must be an existing absolute file")
    return [str(args.installer_node), str(args.installer_script), "--no-build", "--chain",
            "--local-address", local_ip, "--wait-loader-ms", "120000",
            "--bootstrap", str(args.installer_bootstrap),
            "--template", str(args.installer_template), host_ip]


async def run(args, network):
    global transfer_active
    host_ip = str(network.info().participants[0].ip_address)
    local_ip = str(network.participant().ip_address)
    argv = command(args, host_ip, local_ip)
    print(f"CIV7_LDN_HOST={host_ip}", flush=True)
    # Close cancellation before spawning, not after an asynchronously forwarded log.
    transfer_active = True
    print("CIV7_LDN_INSTALLING", flush=True)
    found = False
    pending = b""
    async with trio.open_nursery() as nursery:
        process = await nursery.start(partial(trio.run_process, argv,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False))
        async for chunk in process.stdout:
            sys.stdout.buffer.write(chunk)
            sys.stdout.buffer.flush()
            lines = (pending + chunk).split(b"\n")
            pending = lines.pop()[-4096:]
            for line in lines:
                if line.rstrip(b"\r").decode("utf-8", "replace") == INSTALLED:
                    found = True
        if pending.rstrip(b"\r").decode("utf-8", "replace") == INSTALLED:
            found = True
        result = await process.wait()
    if result != 0 or not found:
        raise RuntimeError("Save installation was not confirmed; inspect the Switch log before retrying")
    print("CIV7_LDN_SAVE_INSTALLED", flush=True)
    return 0
