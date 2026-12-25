#!/bin/sh
# Builds out/alpine.img, the ext3 image of our own Linux system for the Kindle:
# the Alpine armv7 minirootfs, the packages in PKGS with their dependencies,
# our overlay in src/rootfs, and the home screen, splash and games. Stages the
# userstore files in kindle/linux/.
set -e
cd "$(dirname "$0")"
A=downloads/alpine
S=out/rootfs-stage
IMG=out/alpine.img
SIZE="${SIZE:-1G}"
RELEASE_TARGET=${RELEASE_TARGET:-common}
case "$RELEASE_TARGET" in common|pw4) ;; *) echo "Unknown release target: $RELEASE_TARGET" >&2; exit 1 ;; esac
# Homebrew keeps e2fsprogs out of PATH. TZ_NAME sets the default time zone,
# which a "timezone" file on the Kindle overrides at boot.
e2() { for d in /opt/homebrew/opt/e2fsprogs/sbin /usr/local/opt/e2fsprogs/sbin /usr/sbin /sbin; do [ -x "$d/$1" ] && { echo "$d/$1"; return; }; done; echo "$1"; }
# Alpine keeps debugfs in a different directory from mke2fs.
MKE2FS=$(e2 mke2fs) DEBUGFS=$(e2 debugfs) E2FSCK=$(e2 e2fsck)
TZ_NAME="${TZ_NAME:-UTC}"
MIRROR=https://dl-cdn.alpinelinux.org/alpine/v3.24
# mupdf-tools renders PDF and EPUB pages for Books and arXiv, and python3 runs
# the code Quill writes in the terminal.
PKGS="dropbear dropbear-scp dropbear-dbclient busybox-extras wpa_supplicant tzdata curl mupdf-tools python3 python3-pyc"

./build-ui.sh
./build-doom.sh >/dev/null
./build-llm.sh >/dev/null

rm -rf "$S" "$IMG"
mkdir -p "$S"
tar -xpzf "$A"/alpine-minirootfs-3.24.2-armv7.tar.gz -C "$S"

# Unpack the packages directly so everything works on first boot. own-init
# registers them with apk from /usr/local/share/inkwell/pkgs the first time
# it runs. They stay out of /root, which is the owner's and moves to the next
# version with an update (inkwell-update carry).
mkdir -p "$S/usr/local/share/inkwell/pkgs"
packages=$(python3 tools/apkdeps.py --installed "$S/lib/apk/db/installed" downloads/APKINDEX.main,downloads/APKINDEX.community $PKGS)
for rp in $packages; do
    p=${rp#*/}
    if [ ! -f "$A/$p.apk" ]; then
        curl -sf --retry 3 -o "$A/$p.apk.part" "$MIRROR/${rp%%/*}/armv7/$p.apk"
        mv "$A/$p.apk.part" "$A/$p.apk"
    fi
    cp "$A/$p.apk" "$S/usr/local/share/inkwell/pkgs/"
    tar -xpzf "$A/$p.apk" -C "$S" --exclude '.SIGN*' --exclude '.PKGINFO' --exclude '.pre-*' --exclude '.post-*' --exclude '.trigger'
done

# Verify the exact offline transaction with apk itself when building in
# Alpine (CI). This catches a stale minirootfs or index before packaging.
if command -v apk >/dev/null 2>&1; then
    apk --root "$PWD/$S" --arch armv7 --no-network --simulate add "$PWD/$S/usr/local/share/inkwell/pkgs/"*.apk
fi

cp -R src/rootfs/. "$S/" # "dir/." copies the contents with both BSD and GNU cp
if [ "$RELEASE_TARGET" = pw4 ]; then touch "$S/etc/own/pw4-release"; fi
# The release version, which inkwell-update compares with GitHub's releases.
[ -n "${INKWELL_VERSION:-}" ] && echo "$INKWELL_VERSION" > "$S/etc/own/version"
# The repository whose releases it updates from (GitHub Actions sets it).
[ -n "${INKWELL_REPO:-}" ] && echo "$INKWELL_REPO" > "$S/etc/own/release-repo"
# The home screen's apps as released, so an update can tell the ones the
# owner added from the ones a release dropped.
cp "$S/etc/own/apps" "$S/etc/own/apps.release"
mkdir -p "$S/root/.ssh" "$S/etc/dropbear" "$S/usr/share/fonts/inkwell" "$S/usr/local/games"
# Your own SSH key (made by ./ssh.sh) and a fixed host key, so rebuilding the
# image doesn't trip SSH's host key check. Release images set NO_KEYS=1 and
# ship neither: each Kindle makes its own host key and reads authorized_keys
# from the userstore.
if [ -z "$NO_KEYS" ]; then
    [ -f keys/kindle_ed25519.pub ] && cp keys/kindle_ed25519.pub "$S/root/.ssh/authorized_keys" && chmod 600 "$S/root/.ssh/authorized_keys"
    [ -f keys/dropbear_ed25519_host_key ] && cp keys/dropbear_ed25519_host_key "$S/etc/dropbear/" && chmod 600 "$S/etc/dropbear/dropbear_ed25519_host_key"
fi
chmod 700 "$S/root" "$S/root/.ssh"
chmod 1777 "$S/tmp"
cp fonts/*.ttf "$S/usr/share/fonts/inkwell/"
for p in home lock splash wifi settings update apps notes sketch browser term chess books arxiv sshapp dashboard library show-picture doom quill quill-code inkllm tap; do cp out/$p "$S/usr/local/bin/"; done
cp out/rd-kindle out/triking "$S/usr/local/games/"
mkdir -p "$S/usr/local/share/doom"
cp downloads/doom/doom1.wad "$S/usr/local/share/doom/" # the shareware episode, free to share
cp "$S/usr/share/zoneinfo/$TZ_NAME" "$S/etc/localtime"
echo "$TZ_NAME" > "$S/etc/timezone"
ln -sf /usr/local/bin/kindle "$S/usr/bin/kindle"
ln -sf /usr/local/bin/tap "$S/usr/bin/tap"
ln -sf /usr/bin/dbclient "$S/usr/bin/ssh" # Dropbear's client, under the name people type
ln -sf /bin/busybox-extras "$S/usr/sbin/udhcpd" # applet links come from an apk trigger we skip

"$MKE2FS" -q -F -t ext3 -L alpine -E root_owner=0:0 -d "$S" "$IMG" "$SIZE"

# mke2fs copies the Mac's uid and gid, so hand every file to root.
(cd "$S" && find . -mindepth 1 | sed 's|^\.||') | while IFS= read -r f; do
    printf 'sif "%s" uid 0\nsif "%s" gid 0\n' "$f" "$f"
done > out/chown.debugfs
"$DEBUGFS" -w -f out/chown.debugfs "$IMG" >/dev/null 2>&1
# 1 means e2fsck tidied something (expected after debugfs), 4 and up that the
# image is still damaged, which must not ship.
rc=0
"$E2FSCK" -fy "$IMG" >/dev/null || rc=$?
if [ $rc -ge 4 ]; then echo "e2fsck found errors it could not fix in $IMG (exit $rc)" >&2; exit 1; fi

mkdir -p kindle/linux
cp src/linux/boot.sh src/linux/ownlinux.conf kindle/linux/
ls -l "$IMG"
