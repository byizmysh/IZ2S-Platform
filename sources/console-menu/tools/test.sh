#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
python3 tools/web.py
python3 tools/font.py build/tools
python3 tools/icons.py
source tools/catalog.sh host
source tools/netlibs.sh host
if [[ ${IZ_EMBED_TEST:-0} == 1 ]]; then
  cp build/tools/tools.ui "$d"
  g++ -std=c++20 -g -O0 -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie -Ibuild/tools tools/integration.cpp "$d/catalog.o" "$d/nro.o" -lcrypto -o "$d/check" "${netlibs[@]}" -lturbojpeg -lminizip -lz -pthread
  cd "$d"
  timeout 40s ./check
  exit
fi
g++ -std=c++20 -g -O0 -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie -Ibuild/tools tools/tests.cpp "$d/catalog.o" "$d/nro.o" -lcrypto -o "$d/check" "${netlibs[@]}" -lturbojpeg -lminizip -lz -pthread
src=$PWD
if [ -f launcher-candidate.nro ]; then cp launcher-candidate.nro "$d/sample.nro";elif [ -f build/tools/tools.nro ]; then cp build/tools/tools.nro "$d/sample.nro";fi
cd "$d"
mkdir sdmc:
mkdir sdmc:/Album
python3 - <<'PY'
from zipfile import ZipFile
from PIL import Image
Image.new("RGB",(1280,720),(30,80,130)).save("sdmc:/Album/screen.jpg")
import struct
with ZipFile('sdmc:/JKSV-test.zip','w') as z:
 meta=bytearray(86)
 struct.pack_into('<IBQQQ',meta,0,0x56534b4a,1,10,20,30)
 meta[37]=1
 meta[-1]=1
 z.writestr('.nx_save_meta.bin',meta)
 z.writestr('slot/save.dat',b'first')
 z.writestr('empty.bin',b'')
for z,p in [('valid','test/a'),('bad','../escaped')]:
 with ZipFile('sdmc:/'+z+'.zip','w') as f:f.writestr(p,b'ok')
PY
if [[ ${IZ_SMB_TEST:-0} == 1 ]];then
 python3 "$src/tools/smb-test.py" python3 "$src/tools/dav-test.py" ./check
else
 python3 "$src/tools/dav-test.py" ./check
fi
