#!/bin/sh
# Install / check / remove NACO's boot-time touch watcher on a rooted Goggles 2 (fw 10.00.81.97). Own device only.
# The G2 port of goggles/install/setup_boot_launch.sh. Everything lives in /cache and /data/local/tmp - nothing is
# written to /system or /vendor, and --remove takes it all back out. See g2/docs/G2-BOOT-LAUNCH.md.
#
#   g2/naco/boot/setup_boot_launch_g2.sh NDK_LLVM_BIN_DIR [LABEL]   install (build watcher, push, plant trigger)
#   g2/naco/boot/setup_boot_launch_g2.sh --check                    show what is installed / running
#   g2/naco/boot/setup_boot_launch_g2.sh --remove                   undo everything this installed
#
# Leaves on the goggles (all in /cache + /data/local/tmp):
#   /cache/naco/naco_keywatch_g2     the touch watcher, labelled LABEL so init runs it in a kmem-capable DJI domain
#   /data/local/tmp/odji/naco.rc     the init service file (label vendor_configs_file), loaded at boot by the trigger
#   /cache/upgrade_test/upgrade_info + UP_INFO_BLK_UP_TEST_SAVED_CMD   DJI's saved-command slot: runs the trigger once
#                                    per boot. The watcher re-plants it right after each start, so it survives reboots.
#
# LABEL (the one G2-specific unknown): the SELinux exec-label whose domain (a) init will transition to for this service
# and (b) has kmem_device so the watcher can switch permissive. G3 used dji_services_exec; on G2 dji_services is NOT in
# kmem_device_access_violators, but dji_sys/dji_display/start_dji_camera/dji_media_server are - so the default is
# dji_sys_exec. If the watcher does not come up in a kmem domain (see --check / the log), try dji_display_exec or
# start_dji_camera_exec. VERIFY ON DEVICE before trusting a boot.
set -e
HERE="$(cd "$(dirname "$0")/../../.." && pwd)"; G="$HERE/g2/naco/boot"; NACO="$HERE/g2/naco"; OUTDIR="$HERE/build/g2boot"
D=/data/local/tmp; O=$D/odji; KW=/cache/naco/naco_keywatch_g2; SLOT=/cache/upgrade_test
TRIGGER='setprop ctl.loadrc /data/local/tmp/odji/naco.rc; setprop dji.naco.boot 1; : upgrade_test'
ENFORCE_ADDR=0x12c85b4        # fw 10.00.81.97 only: verified selinux_enforcing (int; low byte is the flag)
LABEL_DEFAULT=dji_sys_exec
SERIAL="${SERIAL:-987654321ABCDEF}"; bash "$(cd "$(dirname "$0")" && pwd)/../../tools/is_g2.sh" "$SERIAL"; ADB="adb -s $SERIAL"

die() { echo "[!] $*" >&2; exit 1; }

check_device() {
    $ADB get-state >/dev/null 2>&1 || die "no adb device"
    [ "$($ADB shell id -u | tr -d '\r')" = 0 ] || die "adb shell is not root"
    echo "device: $($ADB shell getprop ro.build.display.id | tr -d '\r'), dji build $($ADB shell getprop ro.dji.build.version | tr -d '\r')"
    # the enforce address is firmware-specific: only proceed if the word reads a known value
    ENF=$($ADB shell "/sbin/busybox devmem $ENFORCE_ADDR 32" | tr -d '\r')
    case "$ENF" in 0x00000001|0x00000000) ;; *) die "unexpected value at $ENFORCE_ADDR: '$ENF' (expected 0x00000001 or 0x00000000); not the firmware this was verified on" ;; esac
    echo "enforce word $ENF OK"
}

show() {
    $ADB shell "echo svc=[\$(getprop init.svc.naco_watch)]; echo watcher=\$(pgrep -x naco_keywatch_g2 | tr '\n' ' '); \
        for p in \$(pgrep -x naco_keywatch_g2); do echo \"  ctx \$p: \$(cat /proc/\$p/attr/current 2>/dev/null)\"; done; \
        echo files:; ls -Z $KW $O/naco.rc 2>/dev/null; \
        echo slot: \$(head -1 $SLOT/upgrade_info 2>/dev/null); \
        echo enforce: \$(/sbin/busybox devmem $ENFORCE_ADDR 32); \
        echo '--- log ---'; tail -4 /data/dji/naco_keywatch_g2.log 2>/dev/null" 2>&1 | tr -d '\r' || true
}

case "${1:-}" in
--check) check_device; show; exit 0 ;;
--remove)
    check_device
    $ADB shell "sh $D/naco/naco_g2.sh stop 2>/dev/null; pkill -x naco_keywatch_g2; stop naco_watch 2>/dev/null; true"
    $ADB shell "rm -rf /cache/naco $O/naco.rc $SLOT/UP_INFO_BLK_UP_TEST_SAVED_CMD; : > $SLOT/upgrade_info 2>/dev/null; chmod 600 $SLOT/upgrade_info 2>/dev/null; true"
    echo "removed. Next boot is stock. (/data/dji/naco_keywatch_g2.log kept.)"
    exit 0 ;;
-h|--help|"") sed -n '2,5p' "$0"; exit 0 ;;
esac

NDK="$1"; LABEL="${2:-$LABEL_DEFAULT}"
[ -x "$NDK/aarch64-linux-android28-clang" ] || die "NDK llvm bin dir not found: $NDK"
check_device

mkdir -p "$OUTDIR"
"$NDK/aarch64-linux-android28-clang" -O2 -Wall -I "$NACO" -o "$OUTDIR/naco_keywatch_g2" "$G/naco_keywatch_g2.c" || die "build failed"

$ADB shell "mkdir -p /cache/naco $O" >/dev/null
$ADB push "$OUTDIR/naco_keywatch_g2" $KW >/dev/null
$ADB push "$G/naco.rc" $O/naco.rc >/dev/null
$ADB shell "chmod 755 $KW; chmod 644 $O/naco.rc; chcon u:object_r:${LABEL}:s0 $KW; chcon u:object_r:vendor_configs_file:s0 $O/naco.rc" >/dev/null
echo "labelled $KW as $LABEL"

# plant the trigger for the next boot (DJI upgrade_test saved-command format)
printf '%s' "$TRIGGER" > "$OUTDIR/trigger.bin"
LEN=$(wc -c < "$OUTDIR/trigger.bin" | tr -d ' ')
printf 'upgrade_tag:client_saved_cmd_size\nvalue:0x%x\n' "$LEN" > "$OUTDIR/upgrade_info"
$ADB push "$OUTDIR/trigger.bin" $SLOT/UP_INFO_BLK_UP_TEST_SAVED_CMD >/dev/null
$ADB push "$OUTDIR/upgrade_info" $SLOT/upgrade_info >/dev/null
$ADB shell "chmod 600 $SLOT/upgrade_info $SLOT/UP_INFO_BLK_UP_TEST_SAVED_CMD; sync" >/dev/null

# load + start now too, so it works without a reboot (and so --check can confirm the domain)
$ADB shell "setprop ctl.loadrc $O/naco.rc; stop naco_watch 2>/dev/null; start naco_watch; setprop dji.naco.boot 1" >/dev/null 2>&1 || true
sleep 2
show
echo "installed (label $LABEL). Power-cycle, then a 3 s touchpad hold starts NACO. Verify the watcher ctx above has kmem (dji_sys/etc.); if not, re-run with a different LABEL."