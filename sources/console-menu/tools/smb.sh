#!/bin/bash
set -e
export DEVKITPRO=${TOOLS_SDK:-"$HOME/.local/opt/nx2-relink-0.1.12/devkitpro"}
export DEVKITA64=$DEVKITPRO/devkitA64
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
P=${LIBSMB2_SOURCE:-"$HOME/Antigravity/MyLoveSwitch/outputs/brerun-1.2-series/research-kanso/switch2-gamevault/console/vendor/libsmb2"}
cmake -S "$P" -B build/tools/smb -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/Switch.cmake" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DENABLE_EXAMPLES=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build/tools/smb -j6 --target smb2
