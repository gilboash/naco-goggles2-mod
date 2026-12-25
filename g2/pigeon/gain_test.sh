#!/usr/bin/env bash
# Does an image with one receive gain in every row (bake_m1_8197.py --flat-gain) stop DJI's gain cycle? Receive only, installs nothing.
# Loads IMGDIR's cp_m1_plain.img into the radio's memory the way naco does (gone at the next radio restart), records COUNT short raw captures
# of both receivers, gives the radio back to DJI and removes its files. NACO must be off, transmitter on.
#   [RD=BIN/pigeon_rd] gain_test.sh IMGDIR BIN/pigeon_burst OUTDIR [NF] [COUNT]      ARG: the capture program's count (230; pigeon_dspwatch: 140). RD: also print the gain tables as they lie in memory (read only)
#   SEND=pickf: afterwards 8 s of naco's own sender in that mode too, to send.bin
#   RFNV=FILE: load this copy of rf_nvram.bin (tools/nvram_gain.py) into the radio instead of the one in /cali, which is only ever read
#          NF: 2657 = R6. Levels: tools/gain_steps.py OUTDIR/*.bin
set -eu
I="${1:?image dir}"; BIN="${2:?pigeon_burst}"; O="${3:?outdir}"; NF="${4:-2657}"; N="${5:-4}"; S="${SERIAL:-987654321ABCDEF}"; T=/data/local/tmp/gaintest; mkdir -p "$O"
a() { adb -s "$S" "$@" </dev/null; }
L="$(mktemp)"; trap 'rm -f "$L"' EXIT; cat > "$L" <<'G'
D=/data/local/tmp/naco; T=/data/local/tmp/gaintest; NF=$1; N=$2; ARG=$3; SEND=$4
usb() { for d in /sys/bus/usb/devices/*; do [ -f $d/idVendor ] || continue
  [ "$(cat $d/idVendor)" = 2ca3 ] && [ "$(cat $d/idProduct)" = 5002 ] && { printf '/dev/bus/usb/%03d/%03d\n' "$(cat $d/busnum)" "$(cat $d/devnum)"; return 0; }; done; return 1; }
radio() { timeout ${2:-10} $D/pigeon_adb $DEV "$1" 2>&1 | tr -d '\r' | grep -v faults; }
[ -d $D/naco.lock ] && { echo "NACO RUNNING"; exit; }
[ -e $D/naco-keep-radio ] && { echo "naco-keep-radio is set: remove it first"; exit; }
DEV=$(usb) && radio '/tmp/pigeon_tune show' 4 | grep -q '^pair [1-9]' && { echo "an analog image is already running: radio-down first"; exit; }
cp $D/radio/* $T/radio/ && cp $T/cp_m1_plain.img $T/radio/ && (cd $T/radio && sha256sum cp_m1_plain.img info_plain.img normal_adb_plain.img > SHA256)
sed "s#; R=[^;]*;#; R=$T/radio;#; s#-lt 40 \]#-lt 8 ]#g" $D/naco_g2.sh > $T/up.sh;     # 8 tries, about a minute: a crashed image does not come back
  RN=/cali/sdr/nvram/rf_nvram.bin; [ -f $T/rf_nvram.bin ] && RN=$T/rf_nvram.bin; sed -i 's#rf_nvram:$RF#rf_nvram:'$RN'#' $T/up.sh; grep -q "rf_nvram:$RN" $T/up.sh && echo "calibration: $RN" || { echo "cannot choose the calibration file"; exit; }
 grep -q "; R=$T/radio;" $T/up.sh || { echo "cannot point the loader at the test image"; exit; }
if sh $T/up.sh radio-up > /dev/null 2>&1; then
  DEV=$(usb); want=$(md5sum < $T/brst | cut -c1-32); s=$(base64 -w 0 $T/brst); radio 'rm -f /tmp/brst /tmp/brst.b'; k=0
  while [ $k -lt ${#s} ]; do radio "printf %s ${s:$k:1600} >> /tmp/brst.b"; k=$((k + 1600)); done
  got=$(radio 'busybox base64 -d /tmp/brst.b > /tmp/brst; chmod +x /tmp/brst; rm /tmp/brst.b; busybox md5sum /tmp/brst' | cut -c1-32)
  if [ -f $T/rd ]; then
    want2=$(md5sum < $T/rd | cut -c1-32); s=$(base64 -w 0 $T/rd); radio 'rm -f /tmp/rd /tmp/rd.b'; k=0
    while [ $k -lt ${#s} ]; do radio "printf %s ${s:$k:1600} >> /tmp/rd.b"; k=$((k + 1600)); done
    [ "$(radio 'busybox base64 -d /tmp/rd.b > /tmp/rd; chmod +x /tmp/rd; rm /tmp/rd.b; busybox md5sum /tmp/rd' | cut -c1-32)" = "$want2" ] && for p in 11608dec 11609000 11609200; do echo "mem $p $(radio "/tmp/rd $p $([ $p = 11608dec ] && echo 214 || echo 200)")"; done
  fi
  if [ "$got" = "$want" ]; then
    echo "tune: $(radio "/tmp/pigeon_tune tune $NF" | tr '\n' ' ')"; sleep 20; i=1
    while [ $i -le $N ]; do /data/local/tmp/pigeon_iq_rec $DEV $T/b$i.bin 70000000 > $T/rec.log 2>&1 & p=$!; sleep 1
      radio "busybox nohup /tmp/brst $ARG > /tmp/brst.log 2>&1 < /dev/null &"; last=-1; w=0
      while [ $w -lt 60 ]; do sleep 3; w=$((w + 3)); z=$(ls -l $T/b$i.bin 2>/dev/null | tr -s ' ' | cut -d' ' -f5); [ "$z" = "$last" ] && [ "${z:-0}" -gt 1000000 ] && break; last=$z; done
      kill $p 2>/dev/null; wait $p 2>/dev/null; echo "burst $i: $(radio 'busybox tail -n 1 /tmp/brst.log') ${z:-0} bytes"; i=$((i + 1)); done
    if [ -n "$SEND" ]; then /data/local/tmp/pigeon_iq_rec $DEV $T/send.bin 70000000 > $T/rec.log 2>&1 & p=$!; sleep 1      # naco's own sender, as radio-up put it there
      radio "busybox nohup /tmp/pigeon_iq_direct 8 $SEND > /tmp/iqd2.log 2>&1 < /dev/null &"; sleep 11; kill $p 2>/dev/null; wait $p 2>/dev/null; echo "sender: $(radio 'busybox tail -n 2 /tmp/iqd2.log' | tr '\n' ' ')"; fi
  else echo "the capture program did not arrive"; fi
else echo "radio-up failed"; tail -4 $D/naco.log
  DEV=$(usb) && for k in 1 2; do echo "mailbox: $(radio 'for x in 0 4 8 C; do busybox devmem 0x0F80000$x; done; cat /proc/uptime' 8 | tr '\n' ' ')"; sleep 2; done; fi
sh $D/naco_g2.sh radio-down > /dev/null 2>&1; tail -1 $D/naco.log
G
K=$(a shell "df -k /data | tail -1" | tr -s ' ' | cut -d' ' -f4); [ "$K" -gt $((90000 + N * 42000)) ] || { echo "not enough room: $K kB"; exit 1; }
a shell "rm -rf $T; mkdir -p $T/radio"; a push "$I/cp_m1_plain.img" $T/ >/dev/null; a push "$BIN" $T/brst >/dev/null; a push "$L" $T/run.sh >/dev/null; [ -z "${RFNV:-}" ] || a push "$RFNV" $T/rf_nvram.bin >/dev/null; [ -z "${RD:-}" ] || a push "$RD" $T/rd >/dev/null
a shell "sh $T/run.sh $NF $N ${ARG:-230} ${SEND:-}" | tr -u -d '\r' | tee "$O/gain_test.log"
for ((i = 1; i <= N; i++)); do a pull $T/b$i.bin "$O/b$i.bin" 2>&1 | tail -1; done; [ -z "${SEND:-}" ] || a pull $T/send.bin "$O/send.bin" 2>&1 | tail -1; a shell "rm -rf $T"
