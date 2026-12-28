#!/usr/bin/env python3
"""Build only the user-space default-menu entry, with the public homebrew SDK."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

def identity(p):
    return {"bytes": p.stat().st_size, "sha256": hashlib.sha256(p.read_bytes()).hexdigest()}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    args=parser.parse_args()
    sdk=args.sdk.resolve(); out=args.output.resolve(); src=Path(__file__).resolve().parent
    out.mkdir(parents=True,exist_ok=True)
    lib=sdk/"libounce"
    spec=out/"switch.specs"
    spec.write_text((lib/"switch.specs").read_text().replace(
        "%:getenv(DEVKITPRO /libnx/switch.ld)",str(lib/"switch.ld")))
    compiler=sdk/"devkitA64/bin/aarch64-none-elf-gcc"
    common=[compiler,"-mcpu=cortex-a78c+crypto","-mtp=soft",
         "-fPIE","-std=gnu11","-O2","-Wall","-Wextra","-Werror",
         "-ffunction-sections","-fdata-sections","-D__SWITCH__","-D__SWITCH2__",
         "-I"+str(lib/"include"),src/"menu-entry.c",src/"menu-view.c","-specs="+str(spec),
         "-L"+str(lib/"lib"),"-lounce","-lm"]
    icon=src.parent/"assets/open-kaihen.jpg"
    commands=[]
    for stem,title,shortcut in (("hbmenu","IZ2S / KaiHEN Menu",0),
                                ("open-kaihen","Open KaiHEN Menu",1),
                                ("iz2s-startup","DualBoot Settings",2)):
        elf=out/(stem+".elf")
        nacp=out/(stem+".nacp")
        commands.extend([
            [*common, f"-DIZ_STOCK_SHORTCUT={shortcut}",
             "-Wl,--gc-sections,-Map,"+str(out/(stem+".map")),"-o",elf],
            [sdk/"tools/bin/nacptool","--create",title,"IZMYSH","0.7.0",nacp],
            [sdk/"tools/bin/elf2nro",elf,out/(stem+".nro"),"--nacp="+str(nacp),
             *(["--icon="+str(icon if shortcut==1 else icon.with_name("startup.jpg"))] if shortcut else [])],
        ])
    for cmd in commands:
        subprocess.run(list(map(str,cmd)),check=True,env=dict(os.environ,DEVKITPRO=str(sdk)))
    record={"format":"iz2s.addon.entry-build.v1","consoleVerified":False,
            "sources":{p.name:identity(p) for p in (src/"menu-entry.c",src/"menu-route.h",src/"menu-return.h",src/"menu-preference.h",icon.with_name("startup.jpg"),icon.with_name("startup.svg"),src/"menu-view.c",src/"menu-view.h",src/"menu-assets.h",icon,icon.with_suffix(".svg"),Path(__file__))},
            "toolchain":{str(p):identity(p) for p in (lib/"lib/libounce.a",lib/"switch.ld",
                sdk/"devkitA64/bin/aarch64-none-elf-gcc",sdk/"tools/bin/elf2nro")},
            "commands":[list(map(str,c)) for c in commands],"output":identity(out/"hbmenu.nro"),
            "settings":identity(out/"iz2s-startup.nro"),"shortcut":identity(out/"open-kaihen.nro")}
    (out/"build-record.json").write_text(json.dumps(record,indent=2)+"\n")
    print(json.dumps(record["output"]))

if __name__=="__main__": main()
