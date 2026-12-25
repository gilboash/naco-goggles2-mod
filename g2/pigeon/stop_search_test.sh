#!/bin/bash
# stop_search_test.sh prep|live|restore : DJI stop-search test. live WRITES one command to the radio (volatile).
cd "$(cd "$(dirname "$0")" && pwd)"   # this script's own dir (g2/pigeon)
: "${BINDIR:?}" "${RAWDIR:?}"; export BINDIR RAWDIR
V=${PYTHON:-python3}; S=987654321ABCDEF
DEV=$(adb -s $S shell 'for d in /sys/bus/usb/devices/*; do [ -f "$d/idVendor" ]||continue; [ "$(cat $d/idVendor)" = 2ca3 ]&&[ "$(cat $d/idProduct)" = 5002 ]&&{ printf "/dev/bus/usb/%03d/%03d" "$(cat $d/busnum)" "$(cat $d/devnum)"; break; }; done' </dev/null | tr -d '\r')
[ -n "$DEV" ] || { echo "radio not up"; exit 1; }
p(){ adb -s $S shell "/data/local/tmp/pigeon_adb $DEV '$1'" </dev/null 2>&1 | tr -d '\r' | grep -v faults; }
state(){ p "modem_info.sh cps | head -1; /tmp/pigeon_peek 0x1085FBCC 1; /tmp/pigeon_peek 0x10401E14 1"; }
T=/data/local/tmp
inject(){ [ "$(p 'ls /tmp/st_raw 2>/dev/null')" = /tmp/st_raw ] && return
  B=$(base64 -i $RAWDIR/pigeon_iq_raw | tr -d '\n'); p 'rm -f /tmp/st.b64'
  for ((i=0;i<${#B};i+=1600)); do p "printf %s ${B:$i:1600} >> /tmp/st.b64"; done
  p 'busybox base64 -d /tmp/st.b64 > /tmp/st_raw; chmod +x /tmp/st_raw; busybox md5sum /tmp/st_raw'; md5 -q $RAWDIR/pigeon_iq_raw; }
cap(){ # record on the goggles only; pulled later
  p 'busybox nohup /tmp/st_raw raw >/tmp/st_raw.log 2>&1 </dev/null &' >/dev/null; sleep 1
  adb -s $S shell "rm -f $T/st_$1.bin; $T/pigeon_iq_rec $DEV $T/st_$1.bin 27667200" </dev/null 2>&1 | tail -1; }
fetch(){ for t in "$@"; do ( adb -s $S pull $T/st_$t.bin $BINDIR/iqraw_st_$t.bin >/dev/null 2>&1; o=$($V ../tools/iq_timeline.py $BINDIR/iqraw_st_$t.bin | grep -E 'verdict|skipped'); echo "[$t] $o" ) & done; wait; }
case $1 in
prep) state; p 'stop dji_hdvt_gnd'; sleep 1; echo "service: $(p 'getprop init.svc.dji_hdvt_gnd')"
  p 'exec 3>/dev/dmi_msg_local_cmd && echo device free'; state; inject; cap dry; fetch dry; state;;
live) echo "service: $(p 'getprop init.svc.dji_hdvt_gnd')"; state; cap paused
  k=$((0x$(p "/tmp/pigeon_peek 0x10401E14 1" | awk '{print $2}') & 127))
  echo "== send"; p "printf \"\\316\\372\\355\\376\\003\\100\\077\\002\\000\" > /dev/dmi_msg_local_cmd; echo rc=\$?"
  sleep 1; state
  for j in 0 1; do p "/tmp/pigeon_peek $(printf 0x%x $((0x10fa3a28+((k+j)&127)*0x688))) 8"; done
  cap sent1; cap sent2; state; echo "== VTX no longer needed"; fetch paused sent1 sent2;;
restore) p 'start dji_hdvt_gnd'; sleep 1; p 'getprop init.svc.dji_hdvt_gnd'; state;;
esac
