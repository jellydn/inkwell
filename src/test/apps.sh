#!/bin/sh
# Runs inkwell-apps against file:// catalogs in a scratch root (apps.py).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT HUP INT TERM
python3 -I "$ROOT/src/test/apps.py" "$ROOT/src/rootfs/usr/local/bin/inkwell-apps" "$W"
