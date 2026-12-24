#!/bin/sh
# Runs from the ownlinux upstart job while dbus waits. Mounts our Alpine
# image, takes over the USB port and Wi-Fi chip, and runs own-init inside it.
# Leaving own Linux always goes through a reboot. Going back to the stock UI
# in place once left the image's loop device holding the userstore open, and
# the Kindle and the computer then both wrote to the same FAT partition.
# Lives at /mnt/us/linux/boot.sh.
D=/mnt/base-us/linux
IMG=$D/alpine.img
R=/mnt/own

# Run from a copy, so editing boot.sh on the userstore can't break a running boot.
case "$0" in
/tmp/*) ;;
*) cp "$0" /tmp/ownlinux-boot.sh && exec sh /tmp/ownlinux-boot.sh "$@" ;;
esac
# Keep the log from growing on the userstore for ever: past 256 KB the old
# one moves to boot.log.1, which replaces the one before.
[ "$(wc -c 2>/dev/null < "$D/boot.log" || echo 0)" -gt 262144 ] && mv -f "$D/boot.log" "$D/boot.log.1"
exec >>"$D/boot.log" 2>&1
echo "=== $(date) boot $*"

# Updates. inkwell-update stages a checked release as alpine.img.new and
# boot.sh.new. Only this script swaps images, and only before alpine.img is
# mounted. The image it replaces stays as alpine.img.old, with its boot.sh as
# boot.sh.old, until the next update. After a swap the boot carries on in
# the boot.sh that goes with the image, started with an argument ("switched"
# or "rolled-back"), and a boot.sh with an argument swaps nothing, so a drive
# that has gone read-only cannot keep it swapping.

# Puts the previous image and its boot.sh back, then drops the markers and
# anything staged. Fails, keeping every marker so the next boot tries again,
# if a file cannot be moved back or a marker cannot be removed.
roll_back() {
    if [ -f "$IMG.old" ]; then mv -f "$IMG.old" "$IMG" || return 1; fi
    if [ -f "$D/boot.sh.old" ]; then mv -f "$D/boot.sh.old" "$D/boot.sh" || return 1; fi
    sync
    rm -f "$IMG.new" "$D/boot.sh.new" "$D/UPDATE_READY" "$D/ROLLBACK" "$D/UPDATE_TRYING" || return 1
    sync
}

# The first boot of a new image is its trial. Every release's own-init
# re-arms BOOT_OWN once the home screen has stayed up, so a BOOT_OWN.trying
# still here means the trial never got that far. If the previous version
# cannot be put back, this boot is stock and the markers stay for the next.
if [ $# -eq 0 ]; then
    if [ -f "$D/ROLLBACK" ] || { [ -f "$D/UPDATE_TRYING" ] && [ -f "$D/BOOT_OWN.trying" ]; }; then
        echo "rolling back to the previous image"
        roll_back && exec sh "$D/boot.sh" rolled-back
        echo "could not put the previous image back, booting stock"
        exit 1
    elif [ -f "$D/UPDATE_TRYING" ]; then
        echo "update $(cat "$D/UPDATE_TRYING") confirmed"
        rm -f "$D/UPDATE_TRYING" || echo "could not clear UPDATE_TRYING"
        sync
    fi
fi

# The home screen's "Kindle UI" button asks for one stock boot.
if [ -f "$D/STOCK_ONCE" ]; then
    rm -f "$D/STOCK_ONCE"
    sync
    echo "stock boot requested"
    exit 0
fi

# One shot: until own-init re-arms the flag, a hang or crash makes the next boot stock.
# The switched boot.sh finds it already moved.
if [ -f "$D/BOOT_OWN" ]; then
    mv "$D/BOOT_OWN" "$D/BOOT_OWN.trying" || { echo "could not disarm boot flag, booting stock"; exit 1; }
fi
sync

mounted() { grep -q " $1 " /proc/mounts; }

# Makes the staged update alpine.img, keeping the current pair as .old. The
# old fallback goes and UPDATE_TRYING comes before anything moves, so a power
# cut or a failed step part way leaves roll_back what it needs. Each step is
# checked; boot.sh.old is written in full before it counts.
install_update() {
    rm -f "$IMG.old" "$D/boot.sh.old" "$D/boot.sh.old.part" || return 2
    sync
    mv -f "$D/UPDATE_READY" "$D/UPDATE_TRYING" || return 2
    sync
    cp "$D/boot.sh" "$D/boot.sh.old.part" || return 1
    mv -f "$D/boot.sh.old.part" "$D/boot.sh.old" || return 1
    mv -f "$D/boot.sh.new" "$D/boot.sh" || return 1
    mv -f "$IMG" "$IMG.old" || return 1
    mv -f "$IMG.new" "$IMG" || return 1
    sync
}

# This boot is the update's trial, carried on by its own boot.sh. If a step
# fails before UPDATE_TRYING, nothing has moved and the update waits for the
# next boot; after it, the previous pair goes back.
if [ $# -eq 0 ] && [ -f "$D/UPDATE_READY" ] && [ -f "$IMG.new" ] && [ -f "$D/boot.sh.new" ] && ! mounted $R; then
    echo "installing update $(cat "$D/UPDATE_READY")"
    install_update
    case $? in
    0) exec sh "$D/boot.sh" switched ;;
    2) echo "could not start installing the update, booting this version" ;;
    *) echo "installing the update failed, rolling back"
        roll_back && exec sh "$D/boot.sh" rolled-back
        echo "could not put the previous image back, booting stock"
        exit 1 ;;
    esac
fi

# Stops everything in our system and fully lets go of alpine.img. Fails if the
# image is still open anywhere.
release() {
    # A daemon or loop may take a moment to exit on the first shutdown.
    # Never detach a backing loop while any mount inside the image remains.
    for attempt in 1 2 3 4 5; do
        for p in /proc/[0-9]*; do
            [ "$(readlink "$p/root")" = "$R" ] && kill -9 "${p#/proc/}" 2>/dev/null
        done
        sleep 1
        sync
        for m in $(awk -v r="$R/" 'index($2, r) == 1 {print $2}' /proc/mounts | sort -r); do umount "$m"; done
        if ! awk -v r="$R/" 'index($2, r) == 1 {found=1} END {exit !found}' /proc/mounts; then
            mounted $R && umount -d $R
        fi
        if mounted $R || awk -v r="$R/" 'index($2, r) == 1 {found=1} END {exit !found}' /proc/mounts; then
            continue
        fi
        for b in /sys/block/loop*/loop/backing_file; do
            grep -q alpine.img "$b" 2>/dev/null && losetup -d "/dev/loop/$(basename "$(dirname "$(dirname "$b")")" | sed 's/loop//')"
        done
        sync
        if ! grep -qs alpine.img /sys/block/loop*/loop/backing_file; then return 0; fi
    done
    echo "alpine.img is still in use after five release attempts"
    awk -v r="$R" '$2 == r || index($2, r "/") == 1 {print}' /proc/mounts
    grep -H 'alpine.img' /sys/block/loop*/loop/backing_file 2>/dev/null
    return 1
}

rearm() { [ -f "$D/BOOT_OWN.trying" ] && mv "$D/BOOT_OWN.trying" "$D/BOOT_OWN"; }

[ -d $R ] || { mntroot rw; mkdir -p $R; mntroot ro; }
if ! mounted $R; then
    e2fsck -p "$IMG"
    if ! mount -o loop,noatime -t ext3 "$IMG" $R; then
        echo "mount failed"
        # A failed loop mount can still attach the backing file. Never
        # rename it or expose the userstore to USB until it is detached.
        if ! release; then
            echo "failed mount still holds the image; restarting"
            reboot
            exit 1
        fi
        # A new image that does not even mount goes back at once. If that
        # fails too, BOOT_OWN.trying stays, so "Inkwell: start" retries it.
        if [ "${1-}" = switched ]; then
            roll_back && exec sh "$D/boot.sh" rolled-back
            echo "could not put the previous image back, booting stock"
            exit 1
        fi
        rearm
        exit 1
    fi
fi
# A PW4 release must never start its apps on another board. Check the
# image's marker before binding host filesystems or changing any drivers.
PW4=0
if [ -r /proc/device-tree/compatible ]; then
    tr '\0' ' ' < /proc/device-tree/compatible | grep -q imx6sll && PW4=1
fi
if [ -f "$R/etc/own/pw4-release" ] && [ "$PW4" = 0 ]; then
    echo "PW4-only release: returning to the stock Kindle UI"
    # Keep BOOT_OWN.trying disarmed. A mounted image must never coexist with
    # the stock USB drive, so reboot if releasing the loop fails.
    release && exit 0
    reboot
    exit 1
fi
for m in dev dev/pts proc sys; do mounted "$R/$m" || mount -o bind "/$m" "$R/$m"; done
mkdir -p $R/mnt/us
mounted $R/mnt/us || mount -o bind /mnt/base-us $R/mnt/us

# What differs between Kindles. The PW3 (kernel 3.0) shows the userstore over
# USB with g_file_storage and has an Atheros Wi-Fi chip. The PW4 (kernel 4.1)
# uses g_mass_storage with its own product id and a Broadcom chip, whose
# driver needs firmware paths. Its firmware lists all of that in
# platform_variables, which Amazon's own boot scripts read too. Only the PW4
# reads it, so the PW3 keeps loading exactly the drivers it always has. The
# PW3's kernel has no device tree, and the PW4's names the i.MX6SLL.
wifim_START_CMD_wifi= BOARD_ID_PRODUCT= BOARD_STALL=
[ $PW4 = 1 ] && eval "$(grep -E '^(wifim_START_CMD_wifi|BOARD_ID_PRODUCT|BOARD_STALL)=' /etc/sysconfig/platform_variables 2>/dev/null)"
USB_DRIVE=$(lsmod | awk '$1 == "g_file_storage" || $1 == "g_mass_storage" {print $1; exit}')
echo "board: $([ $PW4 = 1 ] && echo pw4 || echo pw3), usb drive ${USB_DRIVE:-none}"
usb_drive() {
    if [ "$USB_DRIVE" = g_mass_storage ] || [ $PW4 = 1 ]; then
        if [ "$BOARD_STALL" = 0 ]; then
            modprobe g_mass_storage file="" removable=1 idVendor=0x1949 idProduct=$BOARD_ID_PRODUCT stall=0
        else
            modprobe g_mass_storage file="" removable=1 idVendor=0x1949 idProduct=$BOARD_ID_PRODUCT
        fi
    else
        modprobe g_file_storage
    fi
}
wifi_driver() {
    if [ -n "$wifim_START_CMD_wifi" ]; then
        eval "$wifim_START_CMD_wifi"
    else
        modprobe ath6kl_sdio
    fi
}

# The USB port becomes a network link instead of a drive, and the Wi-Fi chip
# is ours. The drivers load while the splash waits, which saves a second or two.
(
    [ -n "$USB_DRIVE" ] && rmmod "$USB_DRIVE"
    modprobe g_ether
    wifi_driver
) &
drivers=$!

chroot $R /usr/local/bin/splash -w 1 "waking up" "press power now for the stock Kindle UI"
pressed=$?
wait $drivers
if [ $pressed -eq 1 ]; then
    echo "power pressed, booting stock this time"
    rmmod g_ether
    usb_drive
    rearm
    # Nothing but the splash has run, so the stock boot can carry on in place.
    release && exit 0
    touch "$D/STOCK_ONCE"
    sync
    reboot
    exit 0
fi

# Amazon's cron and syslog have nothing to do in our system, and neither has
# fsp, its FUSE layer over the userstore (we use /mnt/base-us directly).
stop cron
stop syslog
umount -l /mnt/us
killall fsp 2>/dev/null
iptables -I INPUT -p tcp --dport 22 -j ACCEPT
iptables -I INPUT -p tcp --dport 2222 -j ACCEPT
# SSH over Wi-Fi, which the SSH app turns on and off (nothing listens here otherwise).
iptables -I INPUT -p tcp --dport 2022 -j ACCEPT

# The touch panel's driver is loaded by an upstart job that runs alongside
# this one. It is up long before this on the PW3, but give it a few seconds.
for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do
    grep -q '^B: ABS=' /proc/bus/input/devices && break
    sleep 1
done
grep -q '^B: ABS=' /proc/bus/input/devices || echo "no touch panel yet"

chroot $R /usr/bin/env -i TERM=linux /sbin/own-init
rc=$?
echo "own-init exited $rc"

# 10 to 12 are choices made on the home screen, so own Linux stays the default.
# Anything else leaves the next boot as the flag says. 13 is the crash guard:
# own-init may already have re-armed the flag, since a home screen that
# crashes every few seconds is still running at its 20 second check, so it
# is disarmed again here. Other codes (own-init killed by a reboot typed in
# the terminal, say) keep the flag, as they always have.
case $rc in
10) rearm; touch "$D/STOCK_ONCE" ;;
11 | 12) rearm ;;
13) [ -f "$D/BOOT_OWN" ] && mv -f "$D/BOOT_OWN" "$D/BOOT_OWN.trying" && echo "next boot is stock" ;;
esac
sync
release
sync
if [ $rc -eq 12 ]; then poweroff; else reboot; fi
exit 0
