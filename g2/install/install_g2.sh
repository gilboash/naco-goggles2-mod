#!/usr/bin/env bash
# One-shot, NON-WEB install of NACO mode on YOUR OWN rooted DJI Goggles 2 (e3t_zv900, fw 10.00.81.97).
# Does end-to-end, in one command, everything we do by hand:
#   preflight -> SELinux permissive (this boot) -> stage the radio bridge (die_probe, pigeon_adb) -> build + push NACO
#   and YOUR radio images -> set up the 3 s touchpad no-PC launch -> start NACO.
# Receive-only. RAM-only / reboot-reversible (a power cycle restores the stock radio and UI). Private use, own device only.
#
#   g2/install/install_g2.sh [--no-boot] [--no-start] [--arm] [--remove] [--force] [--gain=-50s|--stock]
#     --no-boot   skip the persistent touch launch     --no-start  install but don't start now
#     --arm       arm the touch listener for this boot instead of starting NACO now
#     --remove    stop NACO and take it all off again   --force   continue on an unexpected firmware (NOT advised)
#     --gain=LVL  hold the receive gain + sender mode (default -50s; also -60s, or an even dB)   --stock  leave both to DJI
#
# env (all default sensibly):
#   SERIAL      adb serial               (default: the only attached device)
#   NDK         Android NDK llvm bin dir (auto-detected)
#   IMGDIR      your baked image folder  (default: the in-repo g2/install/images, else newest ~/Documents/goggles-backups/g2tune-images-81097-*)
#   PIGEON_ADB  path to pigeon_adb       (default: g2/install/prebuilt/pigeon_adb, else kept from the device if already there)
#   GAIN        receive-gain hold        (default -50s; also -60s, an even dB, or "stock"). From THIS unit's /cali, RAM-only, reboot-reversible.
#   LABEL       boot-watcher SELinux exec label (default dji_sys_exec; see G2-BOOT-LAUNCH.md if the hold doesn't launch)
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$H/../.." && pwd)"; G="$REPO/g2"
LABEL="${LABEL:-dji_sys_exec}"
# default image source: the images committed in-repo (self-contained clone), else your newest baked backup folder
if [ -f "$H/images/SHA256" ]; then IMGDEF="$H/images"; else IMGDEF="$(ls -1dt "$HOME"/Documents/goggles-backups/g2tune-images-81097-* 2>/dev/null | head -1 || true)"; fi
IMGDIR="${IMGDIR:-$IMGDEF}"; PIGEON_ADB="${PIGEON_ADB:-$H/prebuilt/pigeon_adb}"; GAIN="${GAIN:--50s}"
BOOT=1; START=1; ARM=0; REMOVE=0; FORCE=0
for a in "$@"; do case "$a" in
    --no-boot) BOOT=0 ;; --no-start) START=0 ;; --arm) ARM=1; START=0 ;; --remove) REMOVE=1 ;; --force) FORCE=1 ;;
    --stock) GAIN=stock ;; --gain=*) GAIN="${a#--gain=}" ;;
    -h|--help) sed -n '2,20p' "$0"; exit 0 ;; *) echo "unknown option: $a"; exit 2 ;;
esac; done

# --- NDK ---
NDK="${NDK:-}"
if [ -z "$NDK" ]; then for d \
    in /usr/local/share/android-ndk/toolchains/llvm/prebuilt/*/bin \
       "$HOME"/Library/Android/sdk/ndk/*/toolchains/llvm/prebuilt/*/bin \
       /usr/local/Caskroom/android-ndk/*/*/toolchains/llvm/prebuilt/*/bin; do
    [ -x "$d/aarch64-linux-android28-clang" ] && { NDK="$d"; break; }; done; fi
[ -n "$NDK" ] && [ -x "$NDK/aarch64-linux-android28-clang" ] || { echo "[!] NDK llvm bin not found; set NDK=/path/.../llvm/prebuilt/<host>/bin"; exit 1; }
CC="$NDK/aarch64-linux-android28-clang"; export NDK

# --- device / serial ---
command -v adb >/dev/null || { echo "[!] adb not found (install Android platform-tools)"; exit 1; }
SERIAL="${SERIAL:-}"
if [ -z "$SERIAL" ]; then
    n=$(adb devices | awk 'NR>1 && $2=="device"{print $1}'); c=$(printf '%s\n' "$n" | sed '/^$/d' | wc -l | tr -d ' ')
    [ "$c" = 1 ] || { echo "[!] expected exactly one adb device (found $c); set SERIAL="; exit 1; }
    SERIAL="$n"
fi
ADB="adb -s $SERIAL"; export SERIAL
bash "$G/tools/is_g2.sh" "$SERIAL"      # stops unless this is a Goggles 2 (the G3 shares the adb serial and must not be touched)
sh_() { $ADB shell "$1" | tr -d '\r'; }
D=/data/local/tmp; DIR=$D/naco
die() { echo "[!] $*" >&2; exit 1; }

echo "== preflight (serial $SERIAL) =="
$ADB get-state >/dev/null 2>&1 || die "no adb device"
[ "$(sh_ 'id -u')" = 0 ] || die "adb shell is not root (need a rooted Goggles 2)"
DEV=$(sh_ 'getprop ro.product.device'); [ "$DEV" = e3t_zv900 ] || die "ro.product.device is '$DEV', not e3t_zv900"
BUILD=$(sh_ 'getprop ro.dji.build.version'); echo "device: $(sh_ 'getprop ro.build.display.id')  (dji build $BUILD)"
if [ "$BUILD" != 10.00.81.97 ] && [ "$FORCE" != 1 ]; then die "firmware is '$BUILD', not 10.00.81.97 (enforce address + radio offsets are firmware-specific). Use --force only if you know what you are doing."; fi

if [ "$REMOVE" = 1 ]; then
    echo "== remove =="
    $ADB push "$H/naco_uninstall_g2.sh" $DIR/naco_uninstall_g2.sh >/dev/null 2>&1 || $ADB shell "mkdir -p $DIR" >/dev/null
    $ADB push "$H/naco_uninstall_g2.sh" $DIR/naco_uninstall_g2.sh >/dev/null
    sh_ "sh $DIR/naco_uninstall_g2.sh" | sed 's/^/  /'
    echo "removed. A power cycle gives the fully stock radio and UI."; exit 0
fi

# --- SELinux permissive for this boot (guarded; the same write the touch launcher makes) ---
ENF=$(sh_ 'busybox devmem 0x12c85b4 32')
case "$ENF" in
    0x00000000) echo "enforce 0x12c85b4=$ENF (already permissive)";;
    0x00000001) echo "enforce 0x12c85b4=$ENF (enforcing): switching permissive for this boot..."; $ADB shell "busybox devmem 0x12c85b4 8 0" >/dev/null
                i=0; while [ $i -lt 15 ] && [ "$(sh_ getenforce)" != Permissive ]; do sleep 1; i=$((i+1)); done
                [ "$(sh_ getenforce)" = Permissive ] || die "could not switch SELinux permissive";;
    *) [ "$FORCE" = 1 ] || die "unexpected enforce word '$ENF' at 0x12c85b4 (expected 0x00000001/0x00000000): not the verified firmware";;
esac

# --- images ---
[ -n "$IMGDIR" ] && [ -f "$IMGDIR/SHA256" ] || die "no image folder (set IMGDIR=/path/to/your/baked/images with cp_m1_plain.img normal_adb_plain.img info_plain.img SHA256 tune.bin)"
( cd "$IMGDIR" && { shasum -a 256 -c SHA256 >/dev/null 2>&1 || sha256sum -c SHA256 >/dev/null 2>&1; } ) || die "images in $IMGDIR do not match their SHA256"
echo "images: $IMGDIR (verified)"

# --- stage the radio bridge on the device (build_install.sh copies these from /data/local/tmp into /naco) ---
echo "== stage die_probe + pigeon_adb =="
OUT="$REPO/build/g2install"; mkdir -p "$OUT"
"$NDK/clang" --target=aarch64-linux-gnu -mcpu=cortex-a53 -O2 -Wall -Wextra -fno-stack-protector -nostdlib -nostdinc -fno-builtin -static -fuse-ld=lld -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096 -o "$OUT/die_probe" "$REPO/third_party/opendji/sdr/die-usb/die_probe.c"
$ADB push "$OUT/die_probe" $D/die_probe >/dev/null; $ADB shell "chmod 755 $D/die_probe" >/dev/null
if [ -f "$PIGEON_ADB" ]; then $ADB push "$PIGEON_ADB" $D/pigeon_adb >/dev/null; $ADB shell "chmod 755 $D/pigeon_adb" >/dev/null; echo "  pigeon_adb <- $PIGEON_ADB"
elif [ "$(sh_ "[ -x $D/pigeon_adb ] && echo y")" = y ]; then echo "  pigeon_adb: already on the device ($D/pigeon_adb)"
else die "pigeon_adb not found: put a copy at $PIGEON_ADB (set PIGEON_ADB=...), or stage it on the device at $D/pigeon_adb"; fi

# --- build NACO and push it + your images (the proven build_install.sh) ---
echo "== build + push NACO and images =="
bash "$G/naco/build_install.sh" "$OUT" "$IMGDIR"

# --- hold the receive gain + set the sender mode (gain_install.sh: a copy of THIS unit's /cali with the release's fixed gain, pushed to radio
#     RAM at bring-up, plus naco-sender-mode=levw; RAM-only, /cali only read. DJI's link search otherwise steps into its overloaded top gain). ---
if [ "$GAIN" = stock ]; then echo "== receive gain: DJI's automatic (stock); sender mode cleared =="; SERIAL="$SERIAL" bash "$G/naco/gain_install.sh" "$OUT/gain" stock | sed 's/^/  /'
else echo "== hold receive gain at $GAIN (sender mode levw) =="; SERIAL="$SERIAL" bash "$G/naco/gain_install.sh" "$OUT/gain" "$GAIN" "$GAIN" | sed 's/^/  /'; fi

# --- no-PC touch launch (inlined from setup_boot_launch_g2.sh, serial-correct) ---
if [ "$BOOT" = 1 ]; then
    echo "== no-PC touch launch =="
    O=$D/odji; KW=/cache/naco/naco_keywatch_g2; SLOT=/cache/upgrade_test
    TRIGGER='setprop ctl.loadrc /data/local/tmp/odji/naco.rc; setprop dji.naco.boot 1; : upgrade_test'
    "$CC" -O2 -Wall -I "$G/naco" -o "$OUT/naco_keywatch_g2" "$G/naco/boot/naco_keywatch_g2.c"
    $ADB shell "mkdir -p /cache/naco $O" >/dev/null
    $ADB push "$OUT/naco_keywatch_g2" $KW >/dev/null
    $ADB push "$G/naco/boot/naco.rc" $O/naco.rc >/dev/null
    $ADB shell "chmod 755 $KW; chmod 644 $O/naco.rc; chcon u:object_r:${LABEL}:s0 $KW; chcon u:object_r:vendor_configs_file:s0 $O/naco.rc" >/dev/null
    TD=$(mktemp -d); printf '%s' "$TRIGGER" > "$TD/trigger.bin"; LEN=$(wc -c < "$TD/trigger.bin" | tr -d ' ')
    printf 'upgrade_tag:client_saved_cmd_size\nvalue:0x%x\n' "$LEN" > "$TD/upgrade_info"
    $ADB push "$TD/trigger.bin" $SLOT/UP_INFO_BLK_UP_TEST_SAVED_CMD >/dev/null; $ADB push "$TD/upgrade_info" $SLOT/upgrade_info >/dev/null; rm -rf "$TD"
    $ADB shell "chmod 600 $SLOT/upgrade_info $SLOT/UP_INFO_BLK_UP_TEST_SAVED_CMD; sync" >/dev/null
    $ADB shell "setprop ctl.loadrc $O/naco.rc; stop naco_watch 2>/dev/null; start naco_watch; setprop dji.naco.boot 1" >/dev/null 2>&1 || true
    sleep 2
    CTX=$(sh_ "for p in \$(pgrep -x naco_keywatch_g2); do cat /proc/\$p/attr/current 2>/dev/null; done")
    echo "  watcher context: ${CTX:-not running yet}"
    case "$CTX" in *dji_sys*|*dji_display*|*start_dji_camera*|*dji_media_server*) ;; *) echo "  [!] not a kmem-capable domain; the boot hold may not switch SELinux. Try LABEL=dji_display_exec or start_dji_camera_exec (see G2-BOOT-LAUNCH.md)." ;; esac
fi

# --- start / arm ---
if [ "$ARM" = 1 ]; then
    echo "== arm touch listener (this boot) =="; sh_ "sh $DIR/naco_g2.sh arm" | sed 's/^/  /'
    echo "armed: hold the touchpad 3 s to start NACO."
elif [ "$START" = 1 ]; then
    echo "== start NACO (radio bring-up ~1 min) =="
    $ADB shell "setsid sh $DIR/naco_g2.sh start </dev/null >>$DIR/naco.log 2>&1 &" >/dev/null
    r=""; i=0
    while [ $i -lt 90 ] && [ -z "$r" ]; do sleep 3; i=$((i+1)); $ADB wait-for-device 2>/dev/null || true
        r=$(sh_ "grep -E 'NACO_STARTED|NACO_STOP_INCOMPLETE|not a Goggles 2|radio not ready|did not stop|did not start' $DIR/naco.log 2>/dev/null | tail -1" || true); done
    case "$r" in
        *NACO_STARTED*) echo "  NACO is on. Tap the touchpad for the menu; hold 3 s to stop.";;
        *) echo "  [!] NACO did not confirm start. Last log lines:"; sh_ "tail -8 $DIR/naco.log" | sed 's/^/    /'; echo "  (power-cycle to return to stock; $DIR/naco.log has the detail)";;
    esac
else
    echo "installed (not started). Start with: adb -s $SERIAL shell sh $DIR/naco_g2.sh start"
fi
echo "done."
