#!/bin/sh
set -eu
IZ2S_PACKAGE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
case "$(uname -s):$(uname -m)" in
  Linux:x86_64) ;;
  *) echo 'This package supports Linux x86_64.' >&2; exit 1;;
esac
command -v node >/dev/null 2>&1 || { echo 'Install Node.js 20.20 or newer.' >&2; exit 1; }
node -e 'const [a,b]=process.versions.node.split(".").map(Number);if(a<20||(a===20&&b<20))throw Error("Node.js 20.20 or newer is required")'
command -v python3 >/dev/null 2>&1 || { echo 'Install Python 3.14 and Pillow.' >&2; exit 1; }
exec python3 -B "$IZ2S_PACKAGE/desktop/install.py" "$@"
