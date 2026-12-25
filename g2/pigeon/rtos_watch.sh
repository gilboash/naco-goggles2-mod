#!/usr/bin/env bash
# Which words of the RTOS's memory follow DJI's gain steps? Read only, installs nothing. Loads IMGDIR's cp image the way naco does (gone at the
# next radio restart), runs pigeon_rtoswatch (src/pigeon_rtoswatch.c) on the radio, prints its report, gives the radio back and removes its
# files. NACO must be off, transmitter on.      rtos_watch.sh IMGDIR BIN/pigeon_rtoswatch OUTDIR [NF]       report: OUTDIR/gain_test.log
set -eu
I="${1:?image dir}"; BIN="${2:?pigeon_burst}"; O="${3:?outdir}"; NF="${4:-2657}"; N=0; S="${SERIAL:-987654321ABCDEF}"; T=/data/local/tmp/gaintest; mkdir -p "$O"
a() { adb -s "$S" "$@" </dev/null; }
L="$(mktemp)"; trap 'rm -f "$L"' EXIT; cat > "$L" <<'G'
D=/data/local/tmp/naco; T=/data/local/tmp/gaintest; NF=$1; N=$2; ARG=$3
usb() { for d in /sys/bus/usb/devices/*; do [ -f $d/idVendor ] || continue
  [ "$(cat $d/idVendor)" = 2ca3 ] && [ "$(cat $d/idProduct)" = 5002 ] && { printf '/dev/bus/usb/%03d/%03d\n' "$(cat $d/busnum)" "$(cat $d/devnum)"; return 0; }; done; return 1; }
radio() { timeout ${2:-10} $D/pigeon_adb $DEV "$1" 2>&1 | tr -d '\r' | grep -v faults; }
[ -d $D/naco.lock ] && { echo "NACO RUNNING"; exit; }
[ -e $D/naco-keep-radio ] && { echo "naco-keep-radio is set: remove it first"; exit; }
DEV=$(usb) && radio '/tmp/pigeon_tune show' 4 | grep -q '^pair [1-9]' && { echo "an analog image is already running: radio-down first"; exit; }
cp $D/radio/* $T/radio/ && cp $T/cp_m1_plain.img $T/radio/ && (cd $T/radio && sha256sum cp_m1_plain.img info_plain.img normal_adb_plain.img > SHA256)
sed "s#; R=[^;]*;#; R=$T/radio;#" $D/naco_g2.sh > $T/up.sh; grep -q "; R=$T/radio;" $T/up.sh || { echo "cannot point the loader at the test image"; exit; }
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
    echo "tune: $(radio "/tmp/pigeon_tune tune $NF" | tr '\n' ' ')"; sleep 20
    radio "busybox nohup /tmp/brst > /tmp/brst.log 2>&1 < /dev/null &"; w=0
    while [ $w -lt 330 ]; do sleep 5; w=$((w + 5)); radio 'busybox tail -n 1 /tmp/brst.log' | grep -q -e 'done' -e 'stopped' -e 'failed' && break; done
    radio 'cat /tmp/brst.log' 20
  else echo "the capture program did not arrive"; fi
else echo "radio-up failed"; tail -4 $D/naco.log; fi
sh $D/naco_g2.sh radio-down > /dev/null 2>&1; tail -1 $D/naco.log
G
K=$(a shell "df -k /data | tail -1" | tr -s ' ' | cut -d' ' -f4); [ "$K" -gt $((90000 + N * 42000)) ] || { echo "not enough room: $K kB"; exit 1; }
a shell "rm -rf $T; mkdir -p $T/radio"; a push "$I/cp_m1_plain.img" $T/ >/dev/null; a push "$BIN" $T/brst >/dev/null; a push "$L" $T/run.sh >/dev/null; [ -z "${RD:-}" ] || a push "$RD" $T/rd >/dev/null
a shell "sh $T/run.sh $NF $N ${ARG:-230}" | tr -d '\r' | tee "$O/gain_test.log"
for ((i = 1; i <= N; i++)); do a pull $T/b$i.bin "$O/b$i.bin" 2>&1 | tail -1; done; a shell "rm -rf $T"
