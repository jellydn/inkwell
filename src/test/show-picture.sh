#!/bin/sh
set -eu
# stb_image.h comes from the system: Debian and Ubuntu's libstb-dev, or
# Alpine's stb.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT HUP INT TERM
${CC:-cc} -std=gnu11 -O1 -g -Wall -Wno-unused-function -Wno-unused-variable -fno-omit-frame-pointer \
    -fsanitize=address,undefined -I"$ROOT/third_party/stb" -I/usr/include/stb \
    "$ROOT/src/test/show-picture.c" -lm -o "$WORK/show-picture"
mkdir "$WORK/files"
ASAN_OPTIONS=detect_leaks=1 "$WORK/show-picture" "$WORK/files"
