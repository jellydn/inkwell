#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
WORK=$(mktemp -d)
trap 'rm -f "$WORK/flash"; rmdir "$WORK"' EXIT HUP INT TERM
${CC:-cc} -std=gnu11 -O1 -g -Wall -Wno-unused-function -Wno-unused-variable -fno-omit-frame-pointer \
    -fsanitize=address,undefined -I"$ROOT/third_party/stb" \
    "$ROOT/src/test/flash.c" -lm -o "$WORK/flash"
"$WORK/flash" 0 8
"$WORK/flash" 1 6 "" 0
"$WORK/flash" 1 6
"$WORK/flash" 1 2 "# a comment
full_refresh_pages = 2"
"$WORK/flash" 1 1 "full_refresh_pages=1"
"$WORK/flash" 1 100 "full_refresh_pages = 500"
"$WORK/flash" 1 6 "#full_refresh_pages = 3
full_refresh_pages = 0"
"$WORK/flash" 1 6 "refresh_log = yes" 1 1
"$WORK/flash" 0 8 "refresh_log=1" 0 1
"$WORK/flash" 1 6 "#refresh_log = yes" 1 0
"$WORK/flash" 1 6 "refresh_log = no" 1 0
"$WORK/flash" 1 3 "refresh_logs = yes
full_refresh_pages = 3" 1 0
"$WORK/flash" ghost 0
"$WORK/flash" ghost 0 "ghost_flash = no"
"$WORK/flash" ghost 1 "ghost_flash = yes"
"$WORK/flash" ghost 1 "refresh_log = yes
ghost_flash = 1"
"$WORK/flash" ghost 0 "ghost_flash = yes" 0
