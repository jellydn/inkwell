#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT HUP INT TERM
mkdir "$WORK/dicts"
${CC:-cc} -std=gnu11 -O1 -g -Wall -Wno-unused-function -Wno-unused-variable -fno-omit-frame-pointer \
    -fsanitize=address,undefined -I"$ROOT/third_party/puff" -DDICT_DIRS="\"$WORK/dicts\"" -DDICT_ORDER="\"$WORK/order.txt\"" \
    "$ROOT/src/test/stardict.c" "$ROOT/third_party/puff/puff.c" -o "$WORK/stardict"
ASAN_OPTIONS=detect_leaks=1 "$WORK/stardict" "$WORK/dicts"
