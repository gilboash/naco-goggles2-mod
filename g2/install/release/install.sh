#!/bin/sh
# NACO G2 mode installer (prebuilt package). Needs only adb on this computer (macOS, Linux, or Git Bash/WSL on Windows).
# For YOUR OWN DJI Goggles 2 (e3t_zv900) on firmware V01.14 / 10.00.81.97, already rooted. Receive only; nothing transmits.
#
#   ./install.sh [--start] [--boot] [--images DIR] [--gain=LVL|--stock]  copy NACO; --start runs it now, --boot the touch launch,
#                 --images DIR pushes YOUR OWN radio images, --gain holds the receive gain + sender mode (default -50s; also -60s or an even dB; needs python3)
#   ./install.sh --check              show what is installed and running
#   ./install.sh --logs               collect logs into naco-g2-logs-<date>.tar.gz to send back
#   ./install.sh --remove             take everything off the goggles again
#   add --force to continue when the firmware version is not the one this was tested on
#
# Everything goes to /data/local/tmp and /cache. Nothing is written to /system, /vendor, the bootloader or the radio's flash.
# The radio image is RAM only: a power cycle restores the stock radio and the stock UI.
#
# RADIO IMAGES: a shareable package (make_release.sh with no flag) does NOT contain them - they are DJI firmware; for a
# live picture pass --images DIR pointing at the folder where YOU baked them from YOUR OWN goggles (cp_m1_plain.img
# normal_adb_plain.img info_plain.img tune.bin SHA256). A self-contained package (make_release.sh --self-contained) carries
# them in bin/radio and uses them automatically. Only ever use images from goggles you own; never share a package that has them.
#
# Git Bash on Windows rewrites arguments that look like paths; turn that off for everything this script runs:
export MSYS2_ARG_CONV_EXCL="*" MSYS_NO_PATHCONV=1
HERE="$(cd "$(dirname "$0")" && pwd)"; B="$HERE/bin"
D=/data/local/tmp; DIR=$D/naco; R=$DIR/radio; O=$D/odji; SLOT=/cache/upgrade_test; KW=/cache/naco/naco_keywatch_g2
DEVICE=e3t_zv900
TESTED_BUILD="10.00.81.97"             # ro.dji.build.version of the fw V01.14 unit this was tested on
ENFORCE_ADDR=0x12c85b4                  # fw 10.00.81.97 only: verified selinux_enforcing (int; low byte is the flag)
LABEL=dji_sys_exec                      # exec-label for the boot watcher's kmem-capable DJI domain (verify on device; see docs)
TRIGGER='setprop ctl.loadrc /data/local/tmp/odji/naco.rc; setprop dji.naco.boot 1; : upgrade_test'
ADB="adb"; [ -n "$SERIAL" ] && ADB="adb -s $SERIAL"
START=; BOOT=; FORCE=; IMAGES=; ACTION=install; GAIN="${GAIN:--50s}"
while [ $# -gt 0 ]; do case "$1" in
    --start) START=1 ;; --boot) BOOT=1 ;; --force) FORCE=1 ;;
    --images) IMAGES="$2"; shift ;;
    --gain) GAIN="$2"; shift ;; --gain=*) GAIN="${1#--gain=}" ;; --stock) GAIN=stock ;;
    --check) ACTION=check ;; --logs) ACTION=logs ;; --remove) ACTION=remove ;;
    -h|--help) sed -n '2,13p' "$0"; exit 0 ;;
    *) echo "unknown option: $1"; exit 2 ;;
esac; shift; done
# self-contained package: if the images were bundled into bin/radio (make_release.sh --self-contained) and no --images was given, use them
[ -z "$IMAGES" ] && [ -f "$B/radio/SHA256" ] && IMAGES="$B/radio"
die() { echo "[!] $*" >&2; exit 1; }
sh_() { $ADB shell "$1" | tr -d '\r'; }
sum() { if command -v shasum >/dev/null 2>&1; then shasum -a 256 "$1" | cut -c1-64; else sha256sum "$1" | cut -c1-64; fi; }

command -v adb >/dev/null || die "adb not found. Install Android platform-tools and try again."
$ADB get-state >/dev/null 2>&1 || die "no goggles found over adb (check the USB cable and that adb works: adb devices)"
if [ -f "$B/is_g2.sh" ]; then bash "$B/is_g2.sh" "$SERIAL" || exit 1; fi   # stops unless this is a Goggles 2 (the G3 shares the adb serial and must not be touched)
[ "$(sh_ 'id -u')" = 0 ] || die "adb shell is not root. NACO needs a rooted Goggles 2."
DEV=$(sh_ 'getprop ro.product.device')
[ "$DEV" = "$DEVICE" ] || die "this device reports ro.product.device '$DEV', not '$DEVICE': this installer is for the DJI Goggles 2 only."
BUILD=$(sh_ 'getprop ro.dji.build.version'); DISP=$(sh_ 'getprop ro.build.display.id')
echo "goggles: $DISP  (dji build $BUILD)"

if [ "$ACTION" = check ]; then
    echo "version: $(sh_ "cat $DIR/NACO_VERSION 2>/dev/null || echo not installed")"
    echo "files:   $(sh_ "ls $DIR/g2_live $DIR/naco_view_g2 $DIR/naco_g2.sh $DIR/naco_logo_540.rgb $DIR/radio/pigeon_iq_direct 2>/dev/null | wc -l") of 5 present"
    echo "watcher: $(sh_ 'getprop init.svc.naco_watch') (running: $(sh_ 'pgrep -x naco_keywatch_g2 | wc -l'))"
    echo "NACO on: $(sh_ "pgrep -x naco_view_g2 >/dev/null 2>&1 && echo yes || echo no")"
    echo "radio:   $(sh_ "cd $R 2>/dev/null && sha256sum -c SHA256 >/dev/null 2>&1 && echo 'images present (verified)' || echo 'no images (pass --images DIR)'")"
    exit 0
fi

if [ "$ACTION" = logs ]; then
    T="naco-g2-logs-$(date +%Y%m%d-%H%M%S)"; mkdir -p "$T"
    { echo "package: $(cat "$HERE/VERSION")"; echo "installed: $(sh_ "cat $DIR/NACO_VERSION 2>/dev/null")"; echo "goggles: $DISP, dji build $BUILD"; } > "$T/info.txt"
    for f in $DIR/naco.log $DIR/live.log $DIR/view.log $DIR/dvr.log $DIR/touch.log /data/dji/naco_keywatch_g2.log; do
        $ADB shell "tail -c 200000 $f 2>/dev/null" > "$T/$(basename "$f")" 2>/dev/null
    done
    tar czf "$T.tar.gz" "$T" && rm -rf "$T" && echo "wrote $T.tar.gz (no serial numbers or personal data are collected; look inside if you like)"
    exit 0
fi

# naco_uninstall_g2.sh (in bin/) stops NACO and deletes the files of every NACO release; install runs it first.
uninstall() { $ADB push "$B/naco_uninstall_g2.sh" $DIR/naco_uninstall_g2.sh >/dev/null && sh_ "sh $DIR/naco_uninstall_g2.sh" | sed 's/^/    /'; }

if [ "$ACTION" = remove ]; then
    [ -f "$B/naco_uninstall_g2.sh" ] || die "package is incomplete (bin/naco_uninstall_g2.sh missing)"
    $ADB shell "mkdir -p $DIR" >/dev/null
    uninstall
    echo "removed. The boot trigger is cleared. A power cycle gives the fully stock radio and UI."
    exit 0
fi

# ---------- install ----------
if [ "$BUILD" != "$TESTED_BUILD" ]; then
    echo "[!] this goggles reports build '$BUILD'; NACO was tested on '$TESTED_BUILD' (firmware V01.14)."
    [ -n "$FORCE" ] || die "not continuing. Different firmware has different radio code and addresses. Use --force only if you know what you are doing."
fi
ENF=$(sh_ "busybox devmem $ENFORCE_ADDR 32")
case "$ENF" in 0x00000001|0x00000000) ;; *) die "unexpected word '$ENF' at $ENFORCE_ADDR (expected 0x00000001 or 0x00000000): this is not the firmware NACO was written for. Nothing was changed." ;; esac
FREE=$(sh_ "df /data" | tail -1 | tr -s ' ' | cut -d' ' -f4)
case "$FREE" in ''|*[!0-9]*) die "could not read the free space on /data ('$FREE')" ;; esac
[ "$FREE" -gt 30000 ] || die "less than 30 MB free on /data ($FREE KB)"
[ -f "$B/g2_live" ] || die "package is incomplete (bin/ missing)"

# After a reboot SELinux is enforcing and even adb push to /data/local/tmp is refused. The word above says this is the
# firmware whose enforce byte we know, so switch it to permissive for this boot (the same write NACO's touch launcher does).
if [ "$ENF" = 0x00000001 ]; then
    echo "[*] SELinux is enforcing: switching to permissive for this boot (a reboot undoes it)..."
    $ADB shell "busybox devmem $ENFORCE_ADDR 8 0" >/dev/null
    i=0; while [ $i -lt 15 ] && [ "$(sh_ getenforce)" != Permissive ]; do sleep 1; i=$((i+1)); done
    [ "$(sh_ getenforce)" = Permissive ] || die "could not switch SELinux to permissive; NACO cannot be installed on this unit as it is"
fi

$ADB shell "mkdir -p $DIR" >/dev/null
$ADB push "$B/naco_uninstall_g2.sh" $DIR/naco_uninstall_g2.sh >/dev/null
set -- $(sh_ "sh $DIR/naco_uninstall_g2.sh --check"); OLDV=$1; OLDBOOT=$2; OLDRUN=$3
if [ "$OLDV" != none ]; then
    echo "[*] NACO $OLDV is on the goggles: stopping it and removing its files first..."
    uninstall
    if [ "$OLDBOOT" = 1 ] && [ -z "$BOOT" ]; then BOOT=1; echo "    (it had the touch-hold launch: setting that up again)"; fi
    [ "$OLDRUN" = 1 ] && echo "    (it was running: its radio image stays in RAM until NACO is started again or the goggles are power-cycled)"
fi

echo "[*] copying files..."
$ADB shell "mkdir -p $R"
$ADB shell "pkill -x naco_view_g2; true"
for f in g2_live naco_view_g2 naco_touch_g2 naco_dvr_g2 pigeon_adb die_probe naco_g2.sh; do $ADB push "$B/$f" $DIR/$f >/dev/null; done
$ADB push "$B/naco_logo_540.rgb" $DIR/naco_logo_540.rgb >/dev/null
for f in pigeon_iq_direct pigeon_tune; do $ADB push "$B/$f" $R/$f >/dev/null; done
$ADB push "$HERE/VERSION" $DIR/NACO_VERSION >/dev/null
$ADB shell "chmod 755 $DIR/g2_live $DIR/naco_view_g2 $DIR/naco_touch_g2 $DIR/naco_dvr_g2 $DIR/pigeon_adb $DIR/die_probe $DIR/naco_g2.sh $R/pigeon_iq_direct $R/pigeon_tune; chmod 644 $DIR/naco_logo_540.rgb $DIR/NACO_VERSION"

if [ -n "$IMAGES" ]; then
    [ -f "$IMAGES/SHA256" ] || die "no SHA256 in '$IMAGES'. --images must point at the folder you baked the images in."
    ( cd "$IMAGES" && shasum -a 256 -c SHA256 >/dev/null 2>&1 ) || ( cd "$IMAGES" && sha256sum -c SHA256 >/dev/null 2>&1 ) || die "the images in '$IMAGES' do not match their SHA256. Nothing was pushed."
    echo "[*] pushing your radio images from $IMAGES (your own goggles only)..."
    for f in cp_m1_plain.img normal_adb_plain.img info_plain.img tune.bin SHA256; do
        [ -f "$IMAGES/$f" ] || die "missing $f in $IMAGES"; $ADB push "$IMAGES/$f" $R/$f >/dev/null
    done
    sh_ "cd $R && sha256sum -c SHA256" | sed 's/^/    /'
fi

# receive-gain hold + sender mode: a copy of THIS unit's /cali rf_nvram.bin with the release's fixed gain (bin/nvram_gain.py), pushed
# to radio RAM at bring-up so DJI's link search can't step into its overloaded top gain (speckled fields); plus naco-sender-mode=levw
# for the colour. /cali is only read; a power cycle restores DJI's own. The browser installer does the same transform in-browser (no
# python). -50s = -50 dB held with the highest rows at -70; -60s = -60 with those at -80. Degrades to stock if it can't.
if [ "$GAIN" = stock ]; then sh_ "echo stock > $DIR/naco-gain; rm -f $DIR/naco-sender-mode" >/dev/null; echo "[*] receive gain: DJI's automatic (stock); sender mode cleared"
elif [ -f "$B/nvram_gain.py" ] && command -v python3 >/dev/null 2>&1; then
    echo "[*] holding the receive gain at $GAIN (from your goggles' own calibration)..."
    case "$GAIN" in -50s) GARGS="-50 -40 -70" ;; -60s) GARGS="-60 -40 -80" ;; *s) GARGS= ;; *) GARGS="$GAIN" ;; esac
    TG=$(mktemp -d); CALI=/cali/sdr/nvram/rf_nvram.bin; gok=0
    if [ -n "$GARGS" ] && $ADB pull $CALI "$TG/rf_nvram.bin" >/dev/null 2>&1 && python3 -I "$B/nvram_gain.py" "$TG/rf_nvram.bin" "$TG/rf_nvram_$GAIN.bin" $GARGS >/dev/null 2>&1; then
        printf '%s  %s\n%s  %s\n' "$(sum "$TG/rf_nvram_$GAIN.bin")" "rf_nvram_$GAIN.bin" "$(sum "$TG/rf_nvram.bin")" "$CALI" > "$TG/RFSHA$GAIN"
        $ADB push "$TG/rf_nvram_$GAIN.bin" $R/rf_nvram_$GAIN.bin >/dev/null && $ADB push "$TG/RFSHA$GAIN" $R/RFSHA$GAIN >/dev/null
        if [ "$(sh_ "cd $R && sha256sum -c RFSHA$GAIN >/dev/null 2>&1 && echo yes")" = yes ]; then
            sh_ "echo $GAIN > $DIR/naco-gain; echo levw > $DIR/naco-sender-mode" >/dev/null; echo "    gain held at $GAIN, sender mode levw (a power cycle restores DJI's own)"; gok=1
        fi
    fi
    [ "$gok" = 1 ] || { echo "    [!] could not hold the gain (bad level/read/patch/checksum); leaving gain + sender mode at DJI's automatic"; sh_ "echo stock > $DIR/naco-gain; rm -f $DIR/naco-sender-mode" >/dev/null; }
    rm -rf "$TG"
else
    echo "[!] receive-gain hold needs python3 and bin/nvram_gain.py (not found): leaving gain + sender mode at DJI's automatic."
    echo "    Use the browser installer (no python needed) to hold the gain, or pass --stock to silence this."
    sh_ "echo stock > $DIR/naco-gain; rm -f $DIR/naco-sender-mode" >/dev/null
fi

if [ -n "$BOOT" ]; then
    echo "[*] setting up the touch-hold launch (hold the touchpad 3 s after a power-up to start NACO)..."
    $ADB shell "mkdir -p /cache/naco $O"
    [ -f "$B/naco_keywatch_g2" ] || die "package is incomplete (bin/naco_keywatch_g2 missing)"
    $ADB push "$B/naco_keywatch_g2" $KW >/dev/null
    $ADB push "$B/naco.rc" $O/naco.rc >/dev/null
    $ADB shell "chmod 755 $KW; chmod 644 $O/naco.rc; chcon u:object_r:${LABEL}:s0 $KW; chcon u:object_r:vendor_configs_file:s0 $O/naco.rc" >/dev/null
    TD=$(mktemp -d); printf '%s' "$TRIGGER" > "$TD/trigger.bin"; LEN=$(wc -c < "$TD/trigger.bin" | tr -d ' ')
    printf 'upgrade_tag:client_saved_cmd_size\nvalue:0x%x\n' "$LEN" > "$TD/upgrade_info"
    $ADB push "$TD/trigger.bin" $SLOT/UP_INFO_BLK_UP_TEST_SAVED_CMD >/dev/null; $ADB push "$TD/upgrade_info" $SLOT/upgrade_info >/dev/null; rm -rf "$TD"
    $ADB shell "chmod 600 $SLOT/upgrade_info $SLOT/UP_INFO_BLK_UP_TEST_SAVED_CMD; sync"
    $ADB shell "setprop ctl.loadrc $O/naco.rc; stop naco_watch 2>/dev/null; start naco_watch; setprop dji.naco.boot 1" >/dev/null 2>&1
    sleep 2
    CTX=$(sh_ "for p in \$(pgrep -x naco_keywatch_g2); do cat /proc/\$p/attr/current 2>/dev/null; done")
    echo "    done. After the next power-up, hold the touchpad 3 s to start NACO; hold again to stop. (watcher context: ${CTX:-not running yet})"
    case "$CTX" in *dji_sys*|*dji_display*|*start_dji_camera*|*dji_media_server*) ;; *) echo "    [!] the watcher is not in a kmem-capable domain; the no-PC launch may not switch SELinux at boot. Try a different LABEL (see G2-WEB-INSTALLER.md)." ;; esac
fi

if [ -n "$START" ]; then
    if [ "$(sh_ "cd $R 2>/dev/null && sha256sum -c SHA256 >/dev/null 2>&1 && echo yes")" != yes ]; then
        echo "installed, but no radio images are present so NACO cannot start a picture. Pass --images DIR, then ./install.sh --start."
        exit 0
    fi
    echo "[*] starting NACO now (radio bring-up takes about a minute)..."
    $ADB shell "setsid sh $DIR/naco_g2.sh start </dev/null >>$DIR/naco.log 2>&1 &"
    R_=; i=0
    while [ $i -lt 90 ]; do
        sleep 3; i=$((i + 1)); $ADB wait-for-device 2>/dev/null
        R_=$($ADB shell "grep -E 'NACO_STARTED|NACO_STOP_INCOMPLETE|not a Goggles 2|radio not ready|did not stop|did not start' $DIR/naco.log 2>/dev/null | tail -1" 2>/dev/null | tr -d '\r')
        [ -n "$R_" ] && break
    done
    case "$R_" in
    *NACO_STARTED*) echo "NACO is on. Tap the touchpad for the menu. Hold the touchpad 3 s (if --boot was used) or ./install.sh --remove to leave." ;;
    *) $ADB shell "tail -8 $DIR/naco.log" 2>/dev/null; echo "[!] NACO did not start (above: the end of its log). Power-cycle the goggles; ./install.sh --logs to report." ;;
    esac
else
    echo "installed. Start it with:  ./install.sh --start   (or power-cycle and hold the touchpad 3 s if you used --boot)"
fi
