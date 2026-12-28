#!/bin/sh
set -eu
cd "$(dirname "$0")"
export PYTHONDONTWRITEBYTECODE=1
mkdir -p build recovered
python3 prepare-local.py
python3 build-library.py
for ext in comp frag;do
 glslangValidator -V -Os -DIZ_CORE_LOCAL_ADD base/sources/run32-launcher/shaders/app.$ext -o build/app.$ext.spv
 spirv-val build/app.$ext.spv
done
python3 build-image.py
if test -f launcher-candidate.nro; then mv launcher-candidate.nro build/last-launcher.nro; fi
python3 build-native.py
