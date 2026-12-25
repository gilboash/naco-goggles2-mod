#!/system/bin/sh
# NACO mode on the DJI Goggles 2 (e3t_zv900): runs on the goggles, no computer needed.
#   sh naco_g2.sh start | stop | status | arm | disarm        arm: one finger held still 3 s on the touchpad starts NACO
#
# Start: DJI's UI stops, the viewer shows "NACO LOADING", the radio gets the receive-only analog image in RAM, the receiver runs.
# Stop (menu, 3 s hold, or this script): everything back; the radio is reset, and DJI's own service gives it DJI's firmware again.
# DJI's link is down only in between. Nothing persistent: a power cycle gives the stock goggles back.
# File naco-no-album: no media server restart after a recording (the album then shows it after the next power-on). 2026-12-22 23:12: after
# such a restart the viewer could not get the VIDEO0 plane (-1001) on the next two starts; not understood yet.
# File naco-no-wave (for comparing): the receiver leaves the wave pattern in (g2_live --no-wave).
# File naco-catch (for looking into it): each time the sync tip finder moves, 6 s of the radio's records go to jump-K.bin (g2_live --catch).
# Sender modes ending in v (levv, pickv): the picture beside the radio's centre (g2_live --aim-low) and the centre's hole left unfilled. Ending in w: across the centre, as up to 0.5.20.
# levw since 0.5.29: the hole filled and the whole swing inside the band (--aim-fit): the burst and the colour of greys fall into it, bare they came out pale and turned.
# File naco-no-edge (for comparing): the colour of bright parts as it arrives, halved by the edge of the radio's band (g2_live --edge 0).
# File naco-no-dot (for comparing): no repair of samples knocked out at the radio's centre (g2_live --no-dot).
# File naco-no-med (for comparing): no median along the lines of the overloaded gain step (g2_live --no-med).
# File naco-no-chold (for comparing): no colour hold through the overloaded gain step (g2_live --no-chold).
# File naco-keep-radio (development): stop leaves the analog image in the radio, so the next start is quick.
#
# After n3/install/naco_n3.sh; the radio bring-up steps are those of OpenDJI's sdr/pigeon_bringup.py (MIT, (c) 2026 LAP87), again
# without modem-pub_key, efuse or bootloader partitions. License: GPL-3.0-or-later.
D=/data/local/tmp/naco; R=$D/radio; L=$D/naco.log; LOCK=$D/naco.lock; T0=
log() { echo "$(date +%T) $*" >> $L; echo "$*"; }
alive() { [ -s "$1" ] && read p b < "$1" && [ "$b" = "$(cat /proc/sys/kernel/random/boot_id)" ] && kill -0 "$p" 2>/dev/null; }
mark() { echo "$2 $(cat /proc/sys/kernel/random/boot_id)" > "$1"; }
end() { # PIDFILE: ask it to stop, then make it
    alive "$1" || { rm -f "$1"; return 0; }; read p b < "$1"; kill "$p"; i=0
    while kill -0 "$p" 2>/dev/null && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done; kill -9 "$p" 2>/dev/null; rm -f "$1"; }
usb() { # VID PID: the device node
    for d in /sys/bus/usb/devices/*; do [ -f $d/idVendor ] || continue
        [ "$(cat $d/idVendor 2>/dev/null)" = $1 ] && [ "$(cat $d/idProduct 2>/dev/null)" = $2 ] && { printf '/dev/bus/usb/%03d/%03d\n' "$(cat $d/busnum)" "$(cat $d/devnum)"; return 0; }; done; return 1; }
usb_wait() { i=0; while [ $i -lt $(($3 * 5)) ]; do usb $1 $2 && return 0; sleep 0.2; i=$((i + 1)); done; return 1; }
radio() { timeout ${2:-10} $D/pigeon_adb $DEV "$1" 2>&1 | tr -d '\r' | grep -v faults; }
# After a power-on the hook's command word (our mailbox in the radio's RAM) holds junk. The hook ignores it, pigeon_tune waits for 0: clear it.
unjam() { radio '[ "$(busybox devmem 0x0F800004)" = 0x50494732 ] && case "$(busybox devmem 0x0F800008)" in 0x00000000|0x00000001|0x00000005) ;; *) busybox devmem 0x0F800008 32 0; echo cleared;; esac' 4 | grep -q cleared && log "radio: junk command cleared"; }
hooked() { DEV=$(usb 2ca3 5002) && radio '/tmp/pigeon_tune show' 4 | grep -q '^pair [1-9]'; }
pulse() { [ -d /sys/class/gpio/gpio0 ] || echo 0 > /sys/class/gpio/export; echo out > /sys/class/gpio/gpio0/direction; echo 0 > /sys/class/gpio/gpio0/value; sleep 1; echo 1 > /sys/class/gpio/gpio0/value; }
put() { # FILE NAME: a small program into the radio's /tmp
    want=$(md5sum < "$1" | cut -c1-32); s=$(base64 -w 0 "$1"); radio "rm -f /tmp/$2 /tmp/$2.b"; k=0
    while [ $k -lt ${#s} ]; do radio "printf %s ${s:$k:1600} >> /tmp/$2.b"; k=$((k + 1600)); done
    [ "$(radio "busybox base64 -d /tmp/$2.b > /tmp/$2; chmod +x /tmp/$2; rm /tmp/$2.b; busybox md5sum /tmp/$2" | cut -c1-32)" = "$want" ]; }

# The receive gain. DJI's radio moves it in steps, the top one overloaded (speckled pictures several times a second). File naco-gain, a level such as
# -44: the radio gets a copy of its calibration file with that one gain in every row (tools/nvram_gain.py), in its RAM only; /cali is only read.
# -60s: -60 with the rows from -40 dB up at -80 (nvram_gain.py IN OUT -60 -40 -80): the radio's first step reads a row there and has 23 dB less
# (2026-12-25: with it the noise level is the same through all three steps).
# No such file, "stock", or a copy that was not made from this /cali file: DJI's own. RFSHA: checksums of the copy and of the original it came from.
# -50s (2026-12-25): -50, and the -70 word in the rows from -40 up, which the first step reads. -60s overloaded close by all the time (ripples).
rf_file() {
    RF=/cali/sdr/nvram/rf_nvram.bin; g=$(cat $D/naco-gain 2>/dev/null); echo stock > $D/gain.now      # gain.now: what the radio really got
    case "$g" in ""|stock) log "gain: DJI's own"; return 0;; -[2-7][02468]|-[2-7][02468]s) ;; *) log "gain: '$g' not understood, DJI's own"; return 0;; esac
    if [ -s $R/RFSHA$g ] && grep -q "  $RF\$" $R/RFSHA$g && grep -q "  rf_nvram_$g.bin\$" $R/RFSHA$g && (cd $R && sha256sum -c RFSHA$g >/dev/null 2>&1); then
        RF=$R/rf_nvram_$g.bin; echo "$g" > $D/gain.now; log "gain: held at $g dB"
    else log "gain: the copy for $g dB is missing or does not fit, DJI's own"; fi
}

# With the gain held there is no overloaded step: the three repairs made for it (wave, colour hold, median) are left out. File naco-repairs: kept.
repairs() { case "$(cat $D/gain.now 2>/dev/null)" in -*) [ -e $D/naco-repairs ] || { echo --no-wave --no-chold --no-med --aim-tip; case "$(cat $D/naco-sender-mode 2>/dev/null)" in *v) echo --aim-low;; levw) echo --aim-fit;; esac; [ -e $D/naco-no-edge ] && echo --edge 0; return; };; esac
    [ -e $D/naco-no-wave ] && echo --no-wave; [ -e $D/naco-no-chold ] && echo --no-chold; [ -e $D/naco-no-med ] && echo --no-med; }

radio_up() {
    if hooked; then log "radio: analog image already running"
    else
        (cd $R && sha256sum -c SHA256 >/dev/null 2>&1) || { log "radio: images missing or damaged"; return 1; }
        rf_file; setprop dji.sdrs_agent_service 0; sleep 0.5; pulse
        n=$(usb_wait 2ca3 0040 10) || { log "radio: no boot loader"; return 1; }
        DIE_PROBE_ALLOW_SEND=1 $D/die_probe $n brload /vendor/modem_firmware/pigeon/bootarea.img >> $L 2>&1
        usb_wait 18d1 d00d 10 > /dev/null || { log "radio: no loader"; return 1; }
        for x in share_info:$R/info_plain.img rta7_nvram:/cali/sdr/nvram/rta7_nvram_r2.bin rf_nvram:$RF amt:/cali/sdr/nvram/amt.bin package:$R/cp_m1_plain.img normal:$R/normal_adb_plain.img; do
            /system/bin/fastboot flash modem-${x%%:*} ${x#*:} >> $L 2>&1 || [ ${x%%:*} = normal ] || { log "radio: loading ${x%%:*} failed"; return 1; }
        done
        DEV=$(usb_wait 2ca3 5002 25) || { log "radio: did not start"; return 1; }
        setprop dji.sdrs_agent_service 1                           # its keep-alive: without it the radio resets after 45 s
        i=0; while [ "$(radio 'echo up' 3)" != up ] && [ $i -lt 20 ]; do sleep 0.5; i=$((i + 1)); done
        put $R/pigeon_tune pigeon_tune && put $R/pigeon_iq_direct pigeon_iq_direct || { log "radio: programs did not arrive"; return 1; }
        radio 'stop dji_hdvt_gnd; sleep 0.5'                     # not a cure for a silent hook, see docs/G2-BOOT-LAUNCH.md
        i=0; while unjam; ! hooked && [ $i -lt 40 ]; do sleep 1; i=$((i + 1)); done
        [ $i -lt 40 ] || { log "radio: the tuning hook does not answer"; return 1; }
        log "radio: analog image loaded"
    fi
    radio 'stop dji_hdvt_gnd; sleep 0.3'; return 0               # keep it stopped: it holds the message device the tuning needs
}
radio_down() {
    [ -e $D/naco-keep-radio ] && { [ -n "$DEV" ] && radio 'start dji_hdvt_gnd'; log "radio: analog image kept"; return 0; }
    setprop dji.sdrs_agent_service 1; sleep 0.5; pulse
    usb_wait 2ca3 5002 30 > /dev/null && log "radio: DJI's own again" || { log "radio: not back (power cycle)"; return 1; }
}
# The better of the two receivers every 1.5 ms (fm_pick.h; it keeps up: 1151 of 1500 us, 2026-12-22). File naco-one-receiver: the first one only.
# The radio's Linux lets real-time programs run 950 ms of each second and then stops them: the sender needs a little more beside the receiver and
# stood still for 25 ms once a second, a field and a half of picture (measured 2026-12-24, VTX off: longest wait for the radio 25 ms -> 3-7 ms,
# lost pieces 3.5 % -> 1.7 %). 990 ms here. The limit is kept per group of programs, in the cpu control files, which the radio does not mount:
# mounted under /tmp. Changed only if it is the 950000 the radio comes with; in RAM, gone with the radio's restart. File naco-rt-stock: leave it.
# Tried again until the radio answers with the number: on 2026-12-25 one call failed ("claim iface 6 failed") and the sender stood still 35 ms a second all flight.
# File naco-rt-full (trial, 2026-12-25): 1000 ms, no pause at all; if the sender hung then, the radio would not answer until its restart.
rt_limit() { [ -e $D/naco-rt-stock ] && return 0
    rt=990000; [ -e $D/naco-rt-full ] && rt=1000000
    i=0; while v=$(radio 'mkdir -p /tmp/cg; grep -q " /tmp/cg " /proc/mounts || mount -t cgroup -o cpu cg /tmp/cg; if [ "$(cat /tmp/cg/cpu.rt_runtime_us)" = 950000 ]; then echo '$rt' > /proc/sys/kernel/sched_rt_runtime_us; echo '$rt' > /tmp/cg/cpu.rt_runtime_us; fi; cat /tmp/cg/cpu.rt_runtime_us' 5 | tail -1); [ "$v" != $rt ] && [ $i -lt 8 ]; do sleep 0.5; i=$((i + 1)); done
    log "radio: real-time limit $v$([ $i -gt 0 ] && echo " (try $((i + 1)))")"; [ "$v" = $rt ] || log "radio: real-time limit NOT set: the picture will stutter once a second"; return 0; }
# File naco-sender-mode (for comparing): one of today, 2, pick, f, 2f, pickf, pickw, levw, pickv, levv (pigeon_iq_direct's modes; today = the first receiver).
sender_on() { how=pick; [ -e $D/naco-one-receiver ] && how=
    case "$(cat $D/naco-sender-mode 2>/dev/null)" in today) how=;; 2|pick|f|2f|pickf|pickw|levw|2w|w|pickv|levv|2v|v) how=$(cat $D/naco-sender-mode);; esac; log "sender: ${how:-first receiver}"
    rt_limit
    radio 'touch /tmp/pigeon_stop; busybox killall pigeon_iq_direct 2>/dev/null; busybox sleep 1; rm -f /tmp/pigeon_stop; busybox nohup sh -c "while [ ! -e /tmp/pigeon_stop ]; do /tmp/pigeon_iq_direct 3600 '$how'; busybox sleep 1; done" > /tmp/iqd.log 2>&1 < /dev/null &'; }
ui_wait() { i=0; while [ "$(getprop init.svc.dji_glasses)" != $1 ] && [ $i -lt 50 ]; do sleep 0.2; i=$((i + 1)); done; [ "$(getprop init.svc.dji_glasses)" = $1 ]; }

# DJI holds the cores at 800 MHz, where the decoder is short of time (docs/G2-FINDINGS.md, 23:45): 1200 while NACO runs, then DJI's again.
# Only from the setting that was measured (governor userspace, 800 MHz). File naco-stock-speed: leave the speed alone. A power cycle resets it.
CF=/sys/devices/system/cpu/cpu0/cpufreq
speed_up() {
    [ -e $D/naco-stock-speed ] && return 0
    [ "$(cat $CF/scaling_governor)" = userspace ] && [ "$(cat $CF/scaling_cur_freq)" = 800000 ] || { log "speed: $(cat $CF/scaling_governor) $(cat $CF/scaling_cur_freq), left alone"; return 0; }
    echo 800000 > $D/speed-was; echo 1200000 > $CF/scaling_setspeed; log "speed: $(cat $CF/scaling_cur_freq)"; }
speed_back() {
    [ -s $D/speed-was ] || return 0
    [ "$(cat $CF/scaling_governor)" = userspace ] && cat $D/speed-was > $CF/scaling_setspeed; rm -f $D/speed-was; log "speed: $(cat $CF/scaling_cur_freq) again"; }

recs() { grep -c " pictures in " $D/dvr.log 2>/dev/null; }      # files the recorder has finished so far
do_stop() {
    log "stop"; touch $D/naco-exit; DEV=$(usb 2ca3 5002)
    alive $D/watch.pid && read p b < $D/watch.pid && [ "$p" != "$$" ] && kill "$p"; rm -f $D/watch.pid
    [ -n "$DEV" ] && [ -e $D/sender-on ] && radio 'touch /tmp/pigeon_stop; busybox killall pigeon_iq_direct'; rm -f $D/sender-on
    end $D/dvr.pid; rm -f $D/dvr.status                            # first: it closes its file on the card
    end $D/live.pid; speed_back
    [ -n "$DEV" ] && radio 'busybox tail -n 300 /tmp/iqd.log' 6 > $D/iqd.log 2>&1     # the sender's own figures: gone with the radio's reset
    if [ "$(recs)" != "$(cat $D/dvr.count 2>/dev/null)" ] && [ ! -e $D/naco-no-album ]; then   # file naco-no-album: see below
        # Something was recorded. DJI's album reads the card only when its media server starts, so that is started again: with DJI's
        # UI still down (a media server restarted under a running UI left the album's player stuck until a power cycle, 2026-12-22)
        # and after our picture is gone (the media server is also the display). The screen is black for a few seconds.
        rc=0; radio_down || rc=1
        end $D/view.pid; timeout 5 $D/naco_view_g2 --restore      # only looks, unless the viewer was killed with the panel on our rate
        setprop dji.media_server 0; sleep 2; setprop dji.media_server 1; sleep 3; log "album: media server started again"
        setprop dji.glasses_service 1; ui_wait running || { log "DJI's UI did not start"; rc=1; }
    else
        setprop dji.glasses_service 1                              # DJI's UI needs a while: it starts behind "NACO OFF"
        rc=0; radio_down || rc=1
        ui_wait running || { log "DJI's UI did not start"; rc=1; }
        i=$(cat $D/naco-off-secs 2>/dev/null); sleep ${i:-12}
        end $D/view.pid; timeout 5 $D/naco_view_g2 --restore      # only looks, unless the viewer was killed with the panel on our rate
    fi
    rm -f $D/naco-exit; rmdir $LOCK 2>/dev/null
    [ $rc = 0 ] && log "NACO_STOPPED" || log "NACO_STOP_INCOMPLETE"; return $rc
}
watch() {
    mark $D/watch.pid $$
    while alive $D/view.pid && alive $D/live.pid && [ ! -e $D/naco-exit ]; do sleep 0.3; done
    [ -e $D/naco-exit ] && log "left from the goggles" || log "viewer or receiver ended"; do_stop
}
fail() { log "$*"; do_stop; exit 1; }
# The logs of the last five starts, logs.1 the newest: a start used to wipe those of the flight before it (2026-12-23).
keep_logs() {
    [ -s $D/live.log ] || return 0
    rm -rf $D/logs.5; for i in 4 3 2 1; do [ -d $D/logs.$i ] && mv $D/logs.$i $D/logs.$((i + 1)); done
    mkdir $D/logs.1 && for f in naco live view iqd; do [ -e $D/$f.log ] && mv $D/$f.log $D/logs.1/; done; return 0
}
do_start() {
    [ "$(getprop ro.product.device)" = e3t_zv900 ] || { echo "not a Goggles 2"; exit 2; }
    if ! mkdir $LOCK 2>/dev/null; then alive $D/view.pid || alive $D/watch.pid && { echo "NACO is already running"; exit 3; }; log "old lock removed"; fi
    keep_logs; : > $L; log "start, NACO G2 $(cat $D/NACO_VERSION 2>/dev/null || echo unnumbered)"; rm -f $D/naco-exit $D/analog.cmd $D/view.log
    setprop dji.glasses_service 0; ui_wait stopped || fail "DJI's UI did not stop"
    nohup $D/naco_view_g2 < /dev/null > /dev/null 2>&1 & mark $D/view.pid $!
    radio_up || fail "radio not ready"
    [ -e $D/naco-exit ] && { log "left while starting"; do_stop; exit 0; }
    set -- $(cat $D/naco.conf 2>/dev/null); echo "set-mode analog band ${1:-R} ch ${2:-8} freq ${3:-5917}" > $D/analog.cmd
    speed_up
    nohup $D/g2_live $(repairs) $([ -e $D/naco-no-dot ] && echo --no-dot) $([ -e $D/naco-catch ] && echo --catch $D) --threads 3 --canvas mem --cmd $D/analog.cmd $D/pigeon_adb $DEV < /dev/null > $D/live.log 2>&1 & mark $D/live.pid $!
    sleep 0.5; touch $D/sender-on; sender_on
    sleep 1; alive $D/live.pid || fail "receiver did not start"
    # the recorder: idle until the menu row GVR makes naco-dvr and there is a picture. NOT YET RUN on the goggles (2026-12-22)
    recs > $D/dvr.count
    rm -f $D/dvr.status; [ -x $D/naco_dvr_g2 ] && { nohup $D/naco_dvr_g2 < /dev/null >> $D/dvr.log 2>&1 & mark $D/dvr.pid $!; }
    nohup sh $D/naco_g2.sh watch < /dev/null > /dev/null 2>&1 &
    log "NACO_STARTED ${1:-R}${2:-8} ${3:-5917} MHz"
}
mkdir -p $D
case "$1" in
start) do_start;;
stop) if alive $D/watch.pid; then touch $D/naco-exit; i=0; while [ -d $LOCK ] && [ $i -lt 90 ]; do sleep 1; i=$((i + 1)); done; tail -1 $L; else do_stop; fi;;
watch) watch;;
arm) alive $D/touch.pid && { echo "already armed"; exit 0; }; nohup $D/naco_touch_g2 < /dev/null >> $D/touch.log 2>&1 & mark $D/touch.pid $!; sleep 0.5; alive $D/touch.pid && echo armed || { tail -1 $D/touch.log; exit 1; };;
disarm) end $D/touch.pid; echo disarmed;;
radio-up) [ ! -d $LOCK ] && radio_up;;                            # development: only the radio, DJI's menus stay
radio-progs) DEV=$(usb 2ca3 5002) && put $R/pigeon_tune pigeon_tune && put $R/pigeon_iq_direct pigeon_iq_direct && echo "in place";;
radio-down) [ ! -d $LOCK ] && radio_down;;
status) for x in touch view live watch; do alive $D/$x.pid && echo "$x: running" || echo "$x: off"; done; echo "DJI UI: $(getprop init.svc.dji_glasses)"; hooked && echo "radio: analog" || echo "radio: DJI's or starting"; tail -1 $D/live.log 2>/dev/null; tail -1 $D/view.log 2>/dev/null;;
*) echo "usage: $0 start | stop | status | arm | disarm"; exit 1;;
esac
