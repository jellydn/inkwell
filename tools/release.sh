#!/bin/sh
# Builds the release: dist/Inkwell-<version>.zip, which unzips onto the
# Kindle's drive as linux/ and documents/. The optional smart and coder
# models are not in the release, because getmodel fetches them from Hugging
# Face on the Kindle.
# The image carries no SSH keys and defaults to UTC.
# Usage: tools/release.sh 1.0.0 [common|pw4]
set -e
cd "$(dirname "$0")/.."
V=${1:?usage: tools/release.sh version [common|pw4]}
TARGET=${2:-$(cat release-target)}
case "$TARGET" in common|pw4) ;; *) echo "Unknown release target: $TARGET" >&2; exit 1 ;; esac
NO_KEYS=1 TZ_NAME=UTC RELEASE_TARGET="$TARGET" INKWELL_VERSION="$V" INKWELL_REPO="${GITHUB_REPOSITORY:-}" ./build-rootfs.sh
R=out/release/Inkwell
rm -rf out/release dist
mkdir -p $R/linux/models $R/documents dist
cp out/alpine.img src/linux/boot.sh src/linux/ownlinux.conf kindle/linux/wifi.conf.example kindle/linux/dashboard.conf.example kindle/linux/dashboard-lines.sh.example kindle/linux/library.conf.example kindle/linux/arxiv.conf.example kindle/linux/sleep.sh.example kindle/linux/sleep-slideshow.sh.example $R/linux/
if [ "$TARGET" = pw4 ]; then cp kindle/linux/display.conf.example "$R/linux/"; fi
echo UTC > $R/linux/timezone
cp downloads/models/SmolLM2-135M-Instruct-Q4_0.gguf $R/linux/models/smollm2-135m-q4_0.gguf
cp kindle/documents/Inkwell\ -\ *.sh $R/documents/
(cd $R && zip -q -r -9 "../../../dist/Inkwell-$V.zip" linux documents)
(cd dist && shasum -a 256 * > SHA256SUMS)
ls -l dist
