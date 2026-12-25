#!/bin/bash
# live_test.sh STEP : first runs of the tuning hook and g2_live on the goggles. BIN = build_live.sh output, IMG = image folder.
#   load            bring up the tuning image (volatile), put the programs in place
#   bench [KHZ]     decoder speed on the test signal (no radio); KHZ: run the goggles' CPUs at that speed meanwhile, then put it back
#   show            the channel pair (read only)
#   tune NF...      pause dji_hdvt_gnd, tune to each NF in turn, 4 s apart, checking the radio after each; the service is started again
#   screen SECS MHZ stream, decode and show on the goggles' screen; DJI's menus keep running; STOPUI=1: stopped meanwhile, then started again
#   live SECS MHZ   stream and decode; pictures and log to $OUT
set -u
S=987654321ABCDEF; T=/data/local/tmp; : "${BIN:?}" "${OUT:?}"; mkdir -p "$OUT"; H="$(cd "$(dirname "$0")" && pwd)"
a(){ adb -s $S "$@" </dev/null; }; DEV=$(cat "$OUT/dev" 2>/dev/null)
q(){ a shell "$T/pigeon_adb $DEV '$1'" 2>&1 | tr -d '\r' | grep -v faults; }
inj(){ local b p=0; b=$(base64 -i "$1" | tr -d '\n'); q "rm -f /tmp/$2 /tmp/$2.b64"; while [ $p -lt ${#b} ]; do q "printf %s ${b:$p:1600} >> /tmp/$2.b64"; p=$((p+1600)); done
  [ "$(q "busybox base64 -d /tmp/$2.b64 > /tmp/$2; chmod +x /tmp/$2; rm /tmp/$2.b64; busybox md5sum /tmp/$2" | cut -c1-32)" = "$(md5 -q "$1")" ] && echo "$2 in place" || { echo "$2 damaged"; exit 1; }; }
alive(){ q 'modem_info.sh cps | head -1; cut -d. -f1 /proc/uptime' | tr '\n' ' '; echo; }
case "${1:-}" in
load) : "${IMG:?}" "${ODJI:?}"; (cd "$IMG" && shasum -a 256 -c SHA256 >/dev/null) || { echo "bad image"; exit 1; }
  (cd "$ODJI/sdr" && python3 pigeon_bringup.py -s $S --keepalive --cp "$IMG/cp_m1_plain.img" --normal "$IMG/normal_adb_plain.img" --info "$IMG/info_plain.img") > "$OUT/bringup.log" 2>&1 || { tail -3 "$OUT/bringup.log"; exit 1; }
  DEV=$(grep -oE "/dev/bus/usb/[0-9/]+" "$OUT/bringup.log" | tail -1); echo "$DEV" > "$OUT/dev"; echo "radio at $DEV"
  inj "$BIN/pigeon_tune" pigeon_tune; inj "$BIN/pigeon_iq_direct" pigeon_iq_direct
  a push "$BIN/g2_live" $T/g2_live | tail -1; a shell chmod 755 $T/g2_live; alive;;
bench) a push "$BIN/g2_live" $T/g2_live >/dev/null; a push "$BIN/ntsc_test.bin" $T/ntsc_test.bin >/dev/null; a shell chmod 755 $T/g2_live
  K=${2:-0}; F=/sys/devices/system/cpu/cpu0/cpufreq/scaling_setspeed
  for t in 1 2 3; do a shell "o=\$(cat $F); [ $K = 0 ] || echo $K > $F; echo \"cpu \$(cat ${F%setspeed}cur_freq) threads $t\"; $T/g2_live --file $T/ntsc_test.bin --ntsc --threads $t --canvas $T/live.bin | tail -2; [ $K = 0 ] || echo \$o > $F; echo \"cpu back to \$(cat ${F%setspeed}cur_freq)\""; done
  a shell rm $T/ntsc_test.bin;;
show) q "/tmp/pigeon_tune show"; alive;;
tune) shift; q "stop dji_hdvt_gnd"; sleep 1; echo "service: $(q 'getprop init.svc.dji_hdvt_gnd')"
  for nf in "$@"; do echo "-- nf $nf ($((nf - 2284 + 5470)) MHz)"; q "/tmp/pigeon_tune tune $nf"; sleep 4; q "/tmp/pigeon_tune show"; alive; done
  q "start dji_hdvt_gnd"; echo "service: $(q 'getprop init.svc.dji_hdvt_gnd')";;
live) N=${2:-10}; [ -z "$(q ps | grep '[p]igeon_iq')" ] || { echo "a sender is already running"; exit 1; }
  a shell "cd $T; ./g2_live --ntsc --threads ${THREADS:-3} --secs $((N + 1)) --freq ${3:-0} --canvas $T/live.bin --shots $T/shot 120 60 6 $DEV" > "$OUT/live.log" 2>&1 & W=$!
  sleep 1; q "rm -f /tmp/pigeon_stop; busybox nohup /tmp/pigeon_iq_direct $N > /tmp/iqd.log 2>&1 </dev/null &"; wait $W
  cat "$OUT/live.log"; sleep 2; q "cat /tmp/iqd.log" | tail -4; for i in 1 2 3 4 5 6; do a pull $T/shot$i.ppm "$OUT/" >/dev/null 2>&1; done; a shell "rm -f $T/shot*.ppm"; alive;;
screen) N=${2:-10}; [ -z "$(q ps | grep '[p]igeon_iq')" ] || { echo "a sender is already running"; exit 1; }
  q "/tmp/pigeon_tune show"; a push "$BIN/g2_view" "$BIN/g2_live" $T/ >/dev/null || exit 1
  a shell "cd $T; chmod 755 g2_view g2_live; end() { [ ${STOPUI:-0} = 0 ] || setprop dji.glasses_service 1; }; trap end EXIT HUP INT TERM
    ./g2_live --ntsc --threads ${THREADS:-3} --secs $((N + 1)) --freq ${3:-0} --canvas $T/live.bin $DEV > lv.log 2>&1 & P=\$!
    sleep 0.5; [ ${STOPUI:-0} = 0 ] || setprop dji.glasses_service 0; ./g2_view $T/live.bin $N 11 | grep g2_view; end; wait \$P; cat lv.log; rm lv.log" > "$OUT/screen.log" 2>&1 & W=$!
  sleep 1; q "rm -f /tmp/pigeon_stop; busybox nohup /tmp/pigeon_iq_direct $N > /tmp/iqd.log 2>&1 </dev/null &"; wait $W
  cat "$OUT/screen.log"; echo "menus: $(a shell getprop init.svc.dji_glasses)"; sleep 1; alive;;
*) sed -n 2,10p "$0"; exit 1;;
esac
