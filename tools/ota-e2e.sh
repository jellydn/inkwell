#!/bin/sh
# Updates over the air from a published GitHub release, end to end, on a
# Linux computer with sudo (GitHub Actions runs it after each release). The
# real inkwell-update finds the release, downloads it, checks SHA256SUMS,
# opens the image with a real loop mount and copies an owner's settings and
# apps into it. Then the release's own boot.sh installs it, confirms it and
# rolls it back, with the Kindle's hardware replaced by stubs.
# Usage: tools/ota-e2e.sh owner/repo version [common|pw4]
set -eu
ROOT=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
REPO=${1:?usage: tools/ota-e2e.sh owner/repo version [common|pw4]}
V=${2:?usage: tools/ota-e2e.sh owner/repo version [common|pw4]}
EDITION=${3:-$(cat "$ROOT/release-target")}
W=$(mktemp -d)
cleanup() {
    for m in "$W/check" "$W/new"; do
        if grep -qs " $m " /proc/mounts; then sudo umount -d "$m" || :; fi
    done
    for m in "$W/check" "$W/new"; do
        if grep -qs " $m " /proc/mounts; then
            echo "ota-e2e: retaining $W because $m is still mounted" >&2
            return 1
        fi
    done
    sudo rm -rf "$W"
}
trap cleanup EXIT HUP INT TERM
U=$W/us/linux
mkdir -p "$W/bin" "$W/etc" "$W/tmp" "$W/own" "$W/proc/bus/input" "$W/sys" "$W/check" "$U"
say() { echo "ota-e2e: $*"; }
fail() { say "FAIL: $*"; cat "$U/boot.log" 2>/dev/null; exit 1; }

# The updater, with the drive, this system's files and the Kindle's mount
# moved into $W. It runs as root, as on the Kindle.
sed -e "s|/mnt/us|$W/us|g" -e "s|/mnt/base-us|$W/us|g" -e "s|/mnt/own\$NEW|$W/new|g" \
    -e "s|/etc/own/version|$W/etc/version|" -e "s|/etc/own/pw4-release|$W/etc/pw4-release|" \
    -e "s|/etc/own/release-repo|$W/etc/release-repo|" \
    -e "s|^OLD=.*|OLD=$W/old|" -e "s|^NEW=.*|NEW=$W/new|" \
    "$ROOT/src/rootfs/usr/local/bin/inkwell-update" > "$W/inkwell-update"
printf '#!/bin/sh\nexec "$@"\n' > "$W/bin/kindle"
# GitHub's API, signed in when there is a token, so shared runners are not
# rate limited.
cat > "$W/bin/curl" <<EOF
#!/bin/sh
for a; do case "\$a" in https://api.github.com/*) [ -n "\${GH_TOKEN:-}" ] && exec $(command -v curl) -H "Authorization: Bearer \$GH_TOKEN" "\$@" ;; esac; done
exec $(command -v curl) "\$@"
EOF
chmod +x "$W/bin/kindle" "$W/bin/curl"
upd() { sudo env PATH="$W/bin:$PATH" GH_TOKEN="${GH_TOKEN:-}" sh "$W/inkwell-update" "$@"; }

# The system before the update: a CI version older than every release, on
# the beta channel when testing a prerelease, with an owner's settings and
# apps that must carry over.
echo 0.0.0-ci > "$W/etc/version"
echo "$REPO" > "$W/etc/release-repo"
[ "$EDITION" = pw4 ] && touch "$W/etc/pw4-release"
case "$V" in *-*) touch "$U/update-beta" ;; esac
mkdir -p "$W/old/etc/own" "$W/old/root" "$W/old/usr/local/bin" "$W/old/etc/dropbear"
cp "$ROOT/src/rootfs/etc/own/apps" "$W/old/etc/own/apps.release"
{ cat "$W/old/etc/own/apps.release"; echo "Verso|book|sh /mnt/us/verso/verso.sh inkwell"; echo "Mine|gear|/usr/local/bin/mine"; echo "Catalog App|book|/usr/local/apps/example/run"; } > "$W/old/etc/own/apps"
cp "$ROOT/src/rootfs/etc/own/keep" "$W/old/etc/own/keep"
echo "CI Kindle" > "$W/old/etc/own/name"
echo "a note" > "$W/old/root/notes.txt"
echo "a host key" > "$W/old/etc/dropbear/dropbear_ed25519_host_key"
printf '#!/bin/sh\necho mine\n' > "$W/old/usr/local/bin/mine"
chmod +x "$W/old/usr/local/bin/mine"
mkdir -p "$W/old/usr/local/apps/example" "$W/old/etc/own/installed"
printf '#!/bin/sh\necho catalog\n' > "$W/old/usr/local/apps/example/run"
chmod +x "$W/old/usr/local/apps/example/run"
printf '{"id":"example","version":"1"}\n' > "$W/old/etc/own/installed/example"
echo "the running image" > "$U/alpine.img"

got=$(upd check)
[ "${got% *}" = "available $V" ] || fail "check offered '$got', expected $V"
say "check offers $V from $REPO ($(upd channel) channel)"
upd download || fail "the download failed"
[ "$(cat "$U/UPDATE_READY")" = "$V" ] || fail "$V is not marked ready"
grep -qs 'alpine\.img\.new' /sys/block/loop*/loop/backing_file && fail "alpine.img.new is still open"
[ "$(cat "$U/alpine.img")" = "the running image" ] || fail "the running image changed"
say "downloaded $V, matched SHA256SUMS and staged it, with no loop left open"

sudo mount -o loop,ro -t ext3 "$U/alpine.img.new" "$W/check"
C=$W/check
[ "$(cat "$C/etc/own/version")" = "$V" ] || fail "the staged image is $(cat "$C/etc/own/version")"
[ "$(cat "$C/etc/own/release-repo" 2>/dev/null)" = "$REPO" ] || fail "the staged image does not update from $REPO"
[ "$(cat "$C/etc/own/name")" = "CI Kindle" ] || fail "the name was not kept"
grep -qxF "Verso|book|sh /mnt/us/verso/verso.sh inkwell" "$C/etc/own/apps" || fail "Verso was not kept"
grep -qxF "Mine|gear|/usr/local/bin/mine" "$C/etc/own/apps" || fail "the owner's app was not kept"
[ -x "$C/usr/local/bin/mine" ] || fail "the owner's program was not kept"
grep -qxF "Catalog App|book|/usr/local/apps/example/run" "$C/etc/own/apps" || fail "the catalog app's home entry was not kept"
[ -x "$C/usr/local/apps/example/run" ] || fail "the catalog app's program was not kept"
cmp "$W/old/etc/own/installed/example" "$C/etc/own/installed/example" || fail "the catalog app's install record was not kept"
[ "$(cat "$C/root/notes.txt")" = "a note" ] || fail "/root was not kept"
[ "$(cat "$C/etc/dropbear/dropbear_ed25519_host_key")" = "a host key" ] || fail "the SSH host key was not kept"
sudo umount -d "$W/check"
say "the staged image is $V, updates from $REPO, and kept the name, Verso, an added app, /root and the host key"

# The boot: the running boot.sh is this checkout's, the staged one is the
# release's, both with their paths moved into $W.
sudo chown -R "$(id -u):$(id -g)" "$W/us"
move() { sed -e "s|/tmp/|$W/tmp/|g" -e "s|/proc/|$W/proc/|g" -e "s|/sys/|$W/sys/|g" \
    -e "s|/mnt/base-us|$W/us|g" -e "s|/mnt/own|$W/own|g" "$1" > "$1.moved" && mv "$1.moved" "$1"; }
cp "$ROOT/src/linux/boot.sh" "$U/boot.sh"
move "$U/boot.sh"
move "$U/boot.sh.new"
cp "$U/boot.sh" "$W/boot.sh.before"
echo "B: ABS=3" > "$W/proc/bus/input/devices"
# A PW4 release only starts on a PW4's board.
if [ "$EDITION" = pw4 ]; then
    mkdir -p "$W/proc/device-tree"
    printf 'fsl,imx6sll\0' > "$W/proc/device-tree/compatible"
fi
cat > "$W/bin/mount" <<EOF
#!/bin/sh
case "\$2" in loop*) sha256sum < "\$5" > "$W/booted" ;; esac
EOF
# own-init: the home screen comes up, which re-arms Inkwell.
cat > "$W/bin/chroot" <<EOF
#!/bin/sh
case "\$2" in */splash) exit 0 ;; esac
[ -f "$U/BOOT_OWN.trying" ] && mv "$U/BOOT_OWN.trying" "$U/BOOT_OWN"
exit 11
EOF
for c in umount mntroot e2fsck losetup lsmod rmmod modprobe stop killall iptables reboot poweroff sleep; do
    printf '#!/bin/sh\n:\n' > "$W/bin/$c"
done
chmod +x "$W"/bin/*
boot() { : > "$W/proc/mounts"; touch "$U/BOOT_OWN"; PATH="$W/bin:$PATH" sh "$U/boot.sh" || :; }
new_sha=$(sha256sum < "$U/alpine.img.new")
old_sha=$(sha256sum < "$U/alpine.img")

boot
grep -q "installing update $V" "$U/boot.log" && grep -q "boot switched" "$U/boot.log" || fail "boot.sh did not install $V"
[ "$(cat "$W/booted")" = "$new_sha" ] || fail "the boot did not start the new image"
[ "$(sha256sum < "$U/alpine.img.old")" = "$old_sha" ] || fail "the running image was not kept as alpine.img.old"
boot
grep -q "update $V confirmed" "$U/boot.log" || fail "the next boot did not confirm $V"
[ ! -e "$U/UPDATE_TRYING" ] || fail "the trial marker is still there"
say "the restart installed $V with the release's boot.sh, and the next restart confirmed it"

sh "$W/inkwell-update" rollback > /dev/null
boot
grep -q "boot rolled-back" "$U/boot.log" || fail "the roll back did not run"
[ "$(cat "$W/booted")" = "$old_sha" ] && [ "$(sha256sum < "$U/alpine.img")" = "$old_sha" ] || fail "the previous image did not come back"
cmp -s "$U/boot.sh" "$W/boot.sh.before" || fail "the previous boot.sh did not come back"
say "rolling back restored the previous image and boot.sh"
say "ok: $V updated over the air from $REPO"
