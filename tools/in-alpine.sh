#!/bin/sh
# Runs a shell command from the repository root in an Alpine container with
# the build's tools, the Linux setup "Build it yourself" in the README
# describes. CI builds with it, and it works the same on any computer with
# Docker. Usage: tools/in-alpine.sh 'QUICK_ONLY=1 tools/fetch.sh && ./build-ui.sh'
set -e
cd "$(dirname "$0")/.."
exec docker run --rm -v "$PWD:/src" -w /src alpine:3.24 sh -c \
    "apk add -q --no-cache clang llvm lld cmake samurai python3 e2fsprogs e2fsprogs-extra perl-utils curl zip binutils && $1"
