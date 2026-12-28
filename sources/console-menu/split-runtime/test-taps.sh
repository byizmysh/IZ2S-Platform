#!/usr/bin/env bash
# Exercise actual libounce pad updates in two isolated VI2 fixture apps.
set -euo pipefail
: "${NS1_NATIVE:?Specify the portable workspace}" "${DEVKITPRO:?Specify devkitPro}"
host=$(realpath -e "${HOST_REPORT:?Specify the host build report}")
launcher=$(cd "$(dirname "$0")/.." && pwd)
cd "$NS1_NATIVE"
name="split-taps-$$"
dir="build/$name"
python3 -B "$launcher/split-runtime/input-fixtures.py" . "$launcher/native-build" "$dir" "$@"
for side in 1 2; do
  "$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc" \
    -specs="$DEVKITPRO/libounce/switch.specs" -D__SWITCH__ -D__SWITCH2__ \
    -DSIDE="$side" -march=armv8-a+crc+crypto -mtp=soft -fPIE -O2 \
    -I"$DEVKITPRO/libounce/include" "$dir/taps.c" \
    -L"$DEVKITPRO/libounce/lib" -lounce -o "$dir/pane$side.elf"
  "$DEVKITPRO/tools/bin/elf2nro" "$dir/pane$side.elf" "$dir/pane$side.nro"
done
python3 -B tools/check-nro-split-local.py --build-report "$host" \
  --label "$name" --quantum-lease --app-pair "$dir"/pane{1,2}.nro \
  --live-launcher "$dir" --require-vi2-teardown
python3 -B "$launcher/split-runtime/check-taps.py" \
  "build/local-game-run-$name" "$dir"/pane{1,2}.nro
if [[ ${1:-} == --slow-right ]]; then
  python3 -B "$launcher/split-runtime/check-controller.py" "build/local-game-run-$name" --slow-right
fi
