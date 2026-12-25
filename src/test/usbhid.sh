#!/bin/sh
# Host test for usb-hid with stub commands in a scratch root: the saved USB
# networking setup is data that comes back as it was and never runs, and a
# stop that cannot unmount FunctionFS or remove the gadget keeps that setup
# so it can run again.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT HUP INT TERM
R=$W/root S=$W/state B=$W/bin LOG=$W/log
mkdir -p "$R/sys/class/udc/ci_hdrc.0" "$R/sys/module/g_ether/parameters" "$R/sys/class/net/usb0" \
    "$R/sys/kernel/config" "$R/run" "$R/proc/4242" "$S" "$B"
: > "$LOG"
checks=0
check() { checks=$((checks + 1)); if ! eval "$1"; then echo "FAIL: $2" >&2; exit 1; fi; }

# The stock boot's g_ether, usb0 and udhcpd; one parameter would run code if
# it were ever sourced.
touch "$S/g_ether" "$S/udhcpd"
echo 00:11:22:33:44:55 > "$R/sys/class/net/usb0/address"
printf '%s\n' "ee:ee:ee:ee:ee:01" > "$R/sys/module/g_ether/parameters/host_addr"
printf '%s\n' '$(touch '"$W"'/pwned)' > "$R/sys/module/g_ether/parameters/iProduct"
printf 'udhcpd\0/etc/own/udhcpd.conf\0;touch\0' > "$R/proc/4242/cmdline"

stub() { printf '#!/bin/sh\n%s\n' "$2" > "$B/$1"; chmod 755 "$B/$1"; }
stub lsmod "[ -f $S/g_ether ] && echo 'g_ether 5010 0'; echo 'usb_f_fs 1 0'"
stub rmmod "echo rmmod \$* >> $LOG; rm -f $S/\$1"
stub chroot "shift; [ \"\$1\" = modprobe ] || exit 1; shift; echo modprobe \$* >> $LOG
m=\$1; touch $S/\$m; [ \$m = g_ether ] && mkdir -p $R/sys/class/net/usb0; exit 0"
stub mountpoint "[ -f $S/mnt\$(echo \$2 | tr / _) ]"
stub mount "eval p=\\\${\$#}; touch $S/mnt\$(echo \$p | tr / _)"
stub umount "[ -f $S/umount_fails ] && exit 1; rm -f $S/mnt\$(echo \$1 | tr / _)"
# configfs: a folder goes only when no folder the owner made is left in
# it; its own strings, configs and functions groups go with it.
stub rmdir "for d; do [ -n \"\$(find \$d -mindepth 1 -type d ! -name strings ! -name configs ! -name functions)\" ] && exit 1; rm -rf \$d; done"
stub ifconfig "if [ \$# = 1 ]; then echo 'usb0 inet addr:192.168.15.244  Bcast:192.168.15.255  Mask:255.255.255.0'; else echo ifconfig \$* >> $LOG; fi"
stub pidof "[ -f $S/udhcpd ] && echo 4242; true"
stub killall "rm -f $S/udhcpd"
stub udhcpd "echo udhcpd \$* >> $LOG; touch $S/udhcpd"
stub sleep ":"

hid() { USB_HID_ROOT=$R PATH=$B:$PATH sh "$ROOT/src/rootfs/usr/local/bin/usb-hid" "$@"; }
G=$R/sys/kernel/config/usb_gadget/inkwell-hid

hid prepare
check '[ -f "$R/run/usb-hid.saved" ] && [ ! -f "$S/g_ether" ] && [ -d "$G/functions/ffs.hid" ]' \
    "prepare saves the setup, unloads g_ether and makes the gadget"
check 'grep -qx "ether dev_addr 00:11:22:33:44:55" "$R/run/usb-hid.saved" && grep -qx "addr 192.168.15.244 255.255.255.0" "$R/run/usb-hid.saved" && grep -qx "udhcpd /etc/own/udhcpd.conf" "$R/run/usb-hid.saved"' \
    "the saved setup holds the MAC, the address and udhcpd's config as data"
check '! grep -q "touch" "$R/run/usb-hid.saved"' "a value with shell code in it is not saved"

# A stop that cannot unmount FunctionFS keeps everything for the next try.
touch "$S/umount_fails"
check '! hid stop 2>/dev/null' "stop fails when FunctionFS stays mounted"
check '[ -f "$R/run/usb-hid.saved" ] && [ ! -f "$S/g_ether" ] && ! grep -q "^modprobe g_ether" "$LOG"' \
    "a failed stop keeps the saved setup and does not load g_ether over the gadget"
rm "$S/umount_fails"

# A gadget folder that will not go is a failure too.
mkdir -p "$G/configs/c.1/strings/0x409/stuck"
check '! hid stop 2>/dev/null && [ -f "$R/run/usb-hid.saved" ]' "stop fails, keeping the setup, when the gadget stays"
rmdir "$G/configs/c.1/strings/0x409/stuck"

hid stop
check '[ ! -d "$G" ] && [ ! -f "$R/run/usb-hid.saved" ] && [ -f "$S/g_ether" ]' \
    "stop removes the gadget, loads g_ether and then forgets the setup"
check 'grep -q "^modprobe g_ether .*host_addr=ee:ee:ee:ee:ee:01" "$LOG" && grep -q "^modprobe g_ether .*dev_addr=00:11:22:33:44:55" "$LOG"' \
    "g_ether comes back with its parameters and the same MAC"
check 'grep -qx "ifconfig usb0 192.168.15.244 netmask 255.255.255.0 up" "$LOG" && grep -qx "udhcpd /etc/own/udhcpd.conf" "$LOG"' \
    "usb0's address and udhcpd come back"
check '[ ! -e "$W/pwned" ] && ! grep -q "touch" "$LOG"' "nothing saved ever runs"
check 'hid stop' "a second stop does nothing and succeeds"

echo "PASS usb-hid: $checks checks"
