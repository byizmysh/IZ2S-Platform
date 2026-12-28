#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
export DEVKITPRO=${TOOLS_SDK:-"$HOME/.local/opt/nx2-relink-0.1.12/devkitpro"}
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
d=build/tools;mkdir -p "$d";port=$DEVKITPRO/portlibs/switch
python3 tools/font.py "$d"
python3 tools/icons.py
python3 tools/web.py
source tools/catalog.sh target
source tools/netlibs.sh target
aarch64-none-elf-g++ -std=gnu++20 -O2 -fno-rtti -ffunction-sections -fdata-sections -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -D__SWITCH__ -D__SWITCH2__ -DIZ_EMBEDDED -isystem "$DEVKITPRO/libounce/include" -isystem "$port/include" -I"$d" -I"$P/include" -Wall -Wextra -c tools/main.cpp -o "$d/embedded.o"
# Keep the Tools JPEG decoder private. The launcher also contains another JPEG ABI.
aarch64-none-elf-ld -r -u tjInitDecompress -u tjDecompressHeader3 -u tjDecompress2 -u tjDestroy "$port/lib/libturbojpeg.a" -o "$d/tj.o"
aarch64-none-elf-objcopy --keep-global-symbol=tjInitDecompress --keep-global-symbol=tjDecompressHeader3 --keep-global-symbol=tjDecompress2 --keep-global-symbol=tjDestroy "$d/tj.o"
printf '%s\n' "$PWD/$d/embedded.o" "$PWD/$d/catalog.o" "$PWD/$smb/lib/libsmb2.a" "$port/lib/libcurl.a" "$port/lib/libexpat.a" "$PWD/$d/tj.o" "$port/lib/libminizip.a" >"$d/embedded.args"
