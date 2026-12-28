#!/usr/bin/env bash
# Run with the launcher SDK and patched ns1-native sources used for this build.
set -eu
cd "$(dirname "$0")/../../.."
: "${IZ_LAUNCHER:?set IZ_LAUNCHER to the SDK source/izlauncher directory}"
: "${NS1_NATIVE:?set NS1_NATIVE to the portable runtime source directory}"
image=${1:?supply the path to the packaged Split image}
a="$IZ_LAUNCHER/legacy"
inc="$IZ_LAUNCHER/../../sdk/sb4/include"
port="$NS1_NATIVE/platform/horizon-arm64/native-portable-v1"
sdk="$NS1_NATIVE/dependencies/hblauncher/sdk"
t=native-build/status/tests
n=native-build/native
d=$(mktemp -d)
trap 'rm -rf -- "$d"' EXIT
ulimit -c 0
san=(-O1 -g -fno-omit-frame-pointer -no-pie -fsanitize=address,undefined)
export UBSAN_OPTIONS=halt_on_error=1
cc -std=gnu11 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -DIZ_USE_LIBC -no-pie \
    -I"$a/relocatable" -I"$n" "$t/split-placement.c" "$a"/relocatable/{loader,address,rebase}.c \
    "$a"/native/{filesystem,memory}.c -o "$d/place"
"$d/place" "$image"
cc -std=gnu11 "${san[@]}" -I"$n" "$t/split-receipt.c" -o "$d/receipt"
"$d/receipt"
g++ -std=c++20 "${san[@]}" -pthread -I"$port" "$t/split-display.cpp" -o "$d/display"
"$d/display"
g++ -std=c++20 "${san[@]}" -pthread -I"$port" "$t/split-interrupt.cpp" -o "$d/interrupt"
"$d/interrupt"
hle="$NS1_NATIVE/platform/sparse-guest-pagetable-v1/full-oracle/source/src"
cp "$hle/core/hle/service/sockets/sockets_translate.cpp" "$d/"
patch --batch --forward --fuzz=0 -p0 -d "$d" -i "$port/split-socket-errors.patch"
g++ -std=c++20 "${san[@]}" -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -I"$hle" -I"$d" "$t/split-socket-errors.cpp" -o "$d/socket-errors"
"$d/socket-errors"
g++ -std=c++20 "${san[@]}" -I"$port" "$t/split-pad-delivery.cpp" -o "$d/pad-delivery"
"$d/pad-delivery"
core="$NS1_NATIVE/platform/paged-physical-coherent-v1/source"
g++ -std=c++20 "${san[@]}" -pthread -DNS1_SPLIT_DATA_GUARD=1 -ffunction-sections \
    -fdata-sections -Wl,--gc-sections -I"$port" -I"$NS1_NATIVE/platform/vixl-game-integration-v1/gpu-coherence-slow-v1/source" -I"$core" \
    -I"$NS1_NATIVE/platform/vixl-game-integration-v1/gpu-owned-translation-owner-v2/source" \
    "$t/split-owner.cpp" "$port"/source/core/{gpu_coherence_gate,reservation_coherence}.cpp \
    "$core/common/reservation_storage.cpp" -o "$d/owner"
"$d/owner"
g++ -std=c++20 "${san[@]}" -I"$port/source/cpu" "$t/split-scalar.cpp" -o "$d/scalar"
"$d/scalar"
g++ -std=c++20 "${san[@]}" -I"$port/source/cpu" "$t/split-branch.cpp" -o "$d/branch"
"$d/branch"
hb="$NS1_NATIVE/dependencies/hblauncher"
"$hb/musl-toolchain/bin/aarch64-linux-musl-g++" -std=c++20 -O2 -march=armv8-a -static \
    -I"$port/source/cpu" "$t/split-half.cpp" -o "$d/half"
LD_LIBRARY_PATH="$hb/root/usr/lib" "$hb/root/usr/bin/qemu-aarch64" "$d/half"
g++ -std=c++20 "${san[@]}" -I"$port/source/cpu" "$t/split-word-fill.cpp" -o "$d/word-fill"
"$d/word-fill"
g++ -std=c++20 "${san[@]}" -I"$port/source/cpu" "$t/split-copy.cpp" -o "$d/copy"
"$d/copy"
g++ -std=c++20 "${san[@]}" -pthread -I"$port/source/cpu" "$t/split-fault.cpp" -o "$d/fault"
"$d/fault"
python3 -B "$NS1_NATIVE/tests/check-split-frame-report.py"
python3 -B "$t/check-pair.py"
python3 -B "$t/check-session.py"
for unit in windows layout audio deadlines launcher; do
    extra=()
    if [[ $unit == launcher || $unit == audio ]]; then extra+=("$n/split-audio.c"); fi
    cc -std=gnu11 "${san[@]}" -I"$inc" "$t/split-$unit.c" "${extra[@]}" -lm -o "$d/$unit"
    "$d/$unit" >"$d/out" 2>&1 || { tail -50 "$d/out"; exit 1; }
    grep -F PASS "$d/out"
done
cc -std=gnu11 -O2 -I"$n" -I"$sdk/include" -I"$sdk/linux" "$NS1_NATIVE/tests/check-split-files.c" \
    "$n/split-files.c" -o "$d/files" -pthread
python3 - "$d" <<'PY'
from pathlib import Path
import sys
d = Path(sys.argv[1])
for side in (0,1):
    root = d/f'work{side}'
    root.mkdir()
    (root/'escape').symlink_to(d,target_is_directory=True)
    (d/f'test{side}.nro').write_bytes(bytes((n*17+29+side)%256 for n in range(524288+137)))
PY
"$d/files" "$d/work0" "$d/test0.nro" "$d/work1" "$d/test1.nro"
cc -std=gnu11 -O2 -I"$inc" "$t/split-compositor.c" -o "$d/composite" -lm -lvulkan
"$d/composite"
