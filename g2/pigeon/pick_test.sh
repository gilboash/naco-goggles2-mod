#!/usr/bin/env bash
# Times pigeon_iq_direct on the radio in each of MODES (default: today pick 2; today = no mode word), 8 s each, and keeps the samples for replay. Receive only.
# Loads the analog image as naco does and gives the radio back to DJI at the end. NACO must be off, transmitter on.
#   LIVE=SECS: afterwards also the installed g2_live on the goggles for that long, with pictures shotN.ppm
#   [MODES="today 2 2f pick pickf"] pick_test.sh BIN/pigeon_iq_direct OUTDIR [NF]       NF: 2657 = R6. Installs nothing; its files on the goggles are removed again.
set -eu
BIN="${1:?binary}"; O="${2:?outdir}"; NF="${3:-2657}"; S="${SERIAL:-987654321ABCDEF}"; T=/data/local/tmp/picktest; mkdir -p "$O"
bash "$(dirname "$0")/../tools/is_g2.sh" "$S"
a() { adb -s "$S" "$@" </dev/null; }
L="$(mktemp)"; trap 'rm -f "$L"' EXIT; cat > "$L" <<'G'
D=/data/local/tmp/naco; T=/data/local/tmp/picktest; NF=$1; LIVE=$2; RTLIM=$3; shift; LOPT="--no-wave --no-chold --no-med --aim-tip"; case "$(cat $D/naco-gain 2>/dev/null)" in -*) ;; *) LOPT=;; esac; MHZ=$((NF - 2284 + 5470)); shift 2; MODES="$*"
[ -d $D/naco.lock ] && { echo "NACO RUNNING"; exit; }
K=$(df -k /data | tail -1 | tr -s " " | cut -d" " -f4); [ "$K" -gt 320000 ] || { echo "not enough room: $K kB"; exit; }
usb() { for d in /sys/bus/usb/devices/*; do [ -f $d/idVendor ] || continue
  [ "$(cat $d/idVendor)" = 2ca3 ] && [ "$(cat $d/idProduct)" = 5002 ] && { printf '/dev/bus/usb/%03d/%03d\n' "$(cat $d/busnum)" "$(cat $d/devnum)"; return 0; }; done; return 1; }
radio() { timeout ${2:-10} $D/pigeon_adb $DEV "$1" 2>&1 | tr -d '\r' | grep -v faults; }
sh $D/naco_g2.sh radio-up > /dev/null 2>&1 || { echo "radio-up failed"; tail -2 $D/naco.log; sh $D/naco_g2.sh radio-down; exit; }
DEV=$(usb)
want=$(md5sum < $T/iqd | cut -c1-32); s=$(base64 -w 0 $T/iqd); radio 'rm -f /tmp/iqd2 /tmp/iqd2.b'; k=0
while [ $k -lt ${#s} ]; do radio "printf %s ${s:$k:1600} >> /tmp/iqd2.b"; k=$((k + 1600)); done
got=$(radio 'busybox base64 -d /tmp/iqd2.b > /tmp/iqd2; chmod +x /tmp/iqd2; rm /tmp/iqd2.b; busybox md5sum /tmp/iqd2' | cut -c1-32)
if [ "$got" = "$want" ]; then
  echo "tune: $(radio "/tmp/pigeon_tune tune $NF" | tr '\n' ' ')"; sleep 20
  # RTLIM: the radio's Linux lets real-time programs run this many us of each second (950000 as it comes: it then stops the sender ~25 ms a second).
  # In RAM only; back at 950000 when the radio is restarted.
  # The radio's kernel keeps the limit per group of programs: the number in /proc only caps what the groups may be given (measured 2026-12-24:
  # 990000 there changed nothing, 900000 was refused). The group's own number is in the cpu control files, which the radio does not mount.
  [ -z "$RTLIM" ] || radio "echo $RTLIM > /proc/sys/kernel/sched_rt_runtime_us; mkdir -p /tmp/cg; grep -q ' /tmp/cg ' /proc/mounts || mount -t cgroup -o cpu cg /tmp/cg; echo was \$(cat /tmp/cg/cpu.rt_runtime_us); echo $RTLIM > /tmp/cg/cpu.rt_runtime_us; echo real-time limit now \$(cat /proc/sys/kernel/sched_rt_runtime_us), group \$(cat /tmp/cg/cpu.rt_runtime_us); grep cpu /proc/cgroups; ls /tmp/cg | busybox head -n 20" 2>&1
  for n in $MODES; do m=${n%%.*}; [ $m = today ] && m=; echo "== $n"      # levw.2: mode levw once more, kept as levw.2.bin
    $D/../pigeon_iq_rec $DEV $T/$n.bin 70000000 > $T/rec.log 2>&1 & p=$!; sleep 1
    radio "busybox nohup /tmp/iqd2 8 $m > /tmp/iqd2.log 2>&1 < /dev/null &"; sleep 11; kill $p 2>/dev/null; wait $p 2>/dev/null; sleep 1
    radio 'busybox tail -n 6 /tmp/iqd2.log'; ls -l $T/$n.bin; done
  # MORE: the same again at these places (file $T/more), with the last mode, one after the other while the radio stays up: nfNNNN.bin
  for x in $(cat $T/more 2>/dev/null); do echo "== nf $x: $(radio "/tmp/pigeon_tune tune $x" | tr '\n' ' ')"; sleep 6
    $D/../pigeon_iq_rec $DEV $T/nf$x.bin 70000000 > $T/rec.log 2>&1 & p=$!; sleep 1
    radio "busybox nohup /tmp/iqd2 8 $m > /tmp/iqd2.log 2>&1 < /dev/null &"; sleep 11; kill $p 2>/dev/null; wait $p 2>/dev/null; sleep 1
    radio 'busybox tail -n 2 /tmp/iqd2.log'; ls -l $T/nf$x.bin; done
  if [ "$LIVE" != 0 ]; then echo "== live $LIVE s, NACO's receiver, no viewer"     # as naco starts them, but the CPU stays at DJI's 800 MHz
    m=$(cat $D/naco-sender-mode 2>/dev/null); radio "busybox nohup /tmp/pigeon_iq_direct $((LIVE + 3)) ${m:-pick} > /tmp/iqd.log 2>&1 < /dev/null &"
    (cd $T && $([ -x $T/g2_live ] && echo $T || echo $D)/g2_live $LOPT $(cat $T/liveopt 2>/dev/null) --threads 3 --secs $LIVE --freq $MHZ --canvas $T/live.cv --shots $T/shot 120 40 8 $DEV) > $T/live.log 2>&1; tail -n 12 $T/live.log; sleep 3; radio 'busybox tail -n 2 /tmp/iqd.log'
    echo "== the radio's limit for real-time programs (read only)"; radio 'cat /proc/sys/kernel/sched_rt_runtime_us /proc/sys/kernel/sched_rt_period_us; dmesg | grep -i throttl | busybox tail -n 3; cat /proc/loadavg; mount | grep cgroup; cat /proc/self/cgroup; for f in $(busybox find /dev /sys/fs/cgroup -name cpu.rt_runtime_us 2>/dev/null); do echo $f $(cat $f) of $(cat ${f%runtime_us}period_us); done; zcat /proc/config.gz 2>/dev/null | grep -E "RT_GROUP|^CONFIG_HZ="'; fi
else echo "the program did not arrive"; fi
sh $D/naco_g2.sh radio-down > /dev/null 2>&1; grep "gain:" $D/naco.log | tail -1; tail -1 $D/naco.log
G
a shell "mkdir -p $T"; a push "$BIN" $T/iqd >/dev/null; a push "$L" $T/run.sh >/dev/null
[ -z "${MORE:-}" ] || a shell "echo '$MORE' > $T/more"
[ -z "${LIVEOPT:-}" ] || a shell "echo '$LIVEOPT' > $T/liveopt"       # LIVEOPT: more options for the receiver
[ -z "${LIVEBIN:-}" ] || { a push "$LIVEBIN" $T/g2_live >/dev/null; a shell "chmod 755 $T/g2_live"; }       # LIVEBIN: a receiver to try in place of the installed one
case "${RTLIM:-}" in ""|9[0-9][0-9]000) ;; *) echo "RTLIM: 900000..999000 only"; exit 1;; esac
a shell "sh $T/run.sh $NF ${LIVE:-0} '${RTLIM:-}' ${MODES:-today pick 2}" | tr -u -d '\r' | tee "$O/pick_test.log"
for m in ${MODES:-today pick 2}; do a pull $T/$m.bin "$O/$m.bin" 2>&1 | tail -1; done
for x in ${MORE:-}; do a pull $T/nf$x.bin "$O/nf$x.bin" 2>&1 | tail -1; done
[ "${LIVE:-0}" = 0 ] || for i in 1 2 3 4 5 6 7 8; do a pull $T/shot$i.ppm "$O/" >/dev/null 2>&1 || true; done; a shell "rm -rf $T"
