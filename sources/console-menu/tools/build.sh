#!/bin/bash
set -eo pipefail
cd "$(dirname "$0")/.."
export DEVKITPRO=${TOOLS_SDK:-"$HOME/.local/opt/nx2-relink-0.1.12/devkitpro"}
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
d=build/tools; mkdir -p "$d"; port=$DEVKITPRO/portlibs/switch
cxx=aarch64-none-elf-g++
flags=(-std=gnu++20 -O2 -fno-rtti -ffunction-sections -fdata-sections -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -D__SWITCH__ -D__SWITCH2__ -isystem "$DEVKITPRO/libounce/include" -isystem "$port/include" -I"$d" -Wall -Wextra)
python3 tools/web.py
python3 tools/font.py "$d"
python3 tools/icons.py
source tools/catalog.sh target
source tools/netlibs.sh target
$cxx "${flags[@]}" tools/main.cpp "$d/catalog.o" "$d/nro.o" -o "$d/tools.elf" -specs="$DEVKITPRO/libounce/switch.specs" -L"$DEVKITPRO/libounce/lib" -L"$port/lib" "${netlibs[@]}" -lturbojpeg -lminizip -lz -lounce -lm -Wl,--gc-sections
nacptool --create 'IZ2S Tools' IZMYSH 0.7.0 "$d/tools.nacp"
elf2nro "$d/tools.elf" "$d/tools.nro" --nacp="$d/tools.nacp" --icon="$DEVKITPRO/libounce/default_icon.jpg"
