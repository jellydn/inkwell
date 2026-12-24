#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT HUP INT TERM
${CC:-cc} -std=gnu11 -O1 -g -Wall -Wno-unused-function -Wno-unused-variable -fno-omit-frame-pointer \
    -fsanitize=address,undefined -I"$ROOT/third_party/stb" \
    "$ROOT/src/test/bookstyle.c" -lm -o "$WORK/bookstyle"
mkdir "$WORK/fonts"
ASAN_OPTIONS=detect_leaks=1 "$WORK/bookstyle" "$WORK/fonts" "$ROOT/fonts/Inter-Regular.ttf"
