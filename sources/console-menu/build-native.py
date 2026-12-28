#!/usr/bin/env python3
"""Build only the user-space NRO, retaining the release Split composition."""
import importlib.util, pathlib, sys, hashlib
ROOT=pathlib.Path(__file__).resolve().parent
OLD=pathlib.Path('/home/k2/Antigravity/MyLoveSwitch/releases/IZ2S-0.5.0-full-local/work')
def module(path,name):
 spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
baseline='--baseline' in sys.argv
native=OLD/'menu-native' if baseline else ROOT/'native-build'
base=OLD/'source' if baseline else ROOT/'base'
builder=module(native/'status/build-homebrew-split.py','launcher_builder')
split=module(native/'status/build-split.py','launcher_split')
original=builder.integrate;builder.integrate=lambda source: split.split_host(original(source))
original_catalog=builder.integrate_catalog;builder.integrate_catalog=lambda source: split.split_catalog(original_catalog(source))
if not baseline:
 assert hashlib.sha256((ROOT/'baseline-verified.nro').read_bytes()).hexdigest()=='10321e5bd4898687de89fcaf64c754dfcf9319a18fbb3c2cb82cd39c1303a8b3'
builder.build(base,ROOT/'recovered/baseline-experiment.json',ROOT/('baseline-verified.nro' if baseline else 'launcher-candidate.nro'),None,base/'sources/ouncevk-stage1/libouncevk.a',base/'sources/run32-launcher/status/app-versions-0.34.json')
