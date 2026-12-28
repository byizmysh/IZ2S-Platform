#!/usr/bin/env bash
# Run from a built launcher checkout. Only temporary fixture files are touched.
set -euo pipefail
cd "$(dirname "$0")/../../.."
tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT
base="$(python3 -c 'import json,pathlib; print(pathlib.Path(json.load(open("local-links.json"))["baseline-verified.nro"]).parent)')"
flags=(-std=gnu11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -no-pie -Inative-build/native -Inative-build/status)
for name in library-profile menu-artwork personal-dialog menu-rollback menu-prefetch menu-ftp-retry menu-handoff; do
  extra=()
  if [[ "$name" == menu-prefetch ]]; then extra+=(-pthread); fi
  if [[ "$name" == personal-dialog ]]; then extra+=(native-build/native/menu-favorites.c); fi
  if [[ "$name" == menu-rollback ]]; then extra+=("$base/base/sources/native-cheese/source/basic-launcher/nro-format.c" -lcrypto); fi
  cc "${flags[@]}" "native-build/status/tests/$name.c" "${extra[@]}" -o "$tmp/$name"
  mkdir "$tmp/$name.data"
  (cd "$tmp/$name.data" && "../$name")
done
python3 -B native-build/status/tests/catalog-index.py
python3 -B native-build/status/tests/menu-media.py
python3 -B native-build/status/tests/brerun-covers.py
python3 -B native-build/status/tests/mtp.py
cc -std=gnu11 -Wall -Wextra -Werror -O2 native-build/status/tests/personal-navigation.c -lvulkan -o "$tmp/navigation"
"$tmp/navigation" build/app.comp.spv
IZ_EXTENDED=1 "$tmp/navigation" build/app.comp.spv
spirv-val build/app.comp.spv
spirv-val build/app.frag.spv
