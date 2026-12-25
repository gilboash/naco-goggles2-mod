#!/bin/bash
# One VTX channel test on the G2 (receive-only, volatile): load image if needed ->
# raw-IQ capture + shape score + NTSC probe -> decoder (luma) for SEC s -> frame PNG.
#
#   chan_test.sh TAG MHZ [m1|pin|IMGDIR]   e.g. chan_test.sh R6 5843 m1
#
# IMG m1  = hook-only image, pin = channel-pin image (dir from M1DIR / PINDIR).
# A reload happens when the radio is not up OR the requested image differs from the
# one loaded by the previous call (tracked in $OUT/.loaded).
# Env: BINDIR (pigeon_adb, pigeon_iq_tx), RAWDIR (pigeon_iq_raw, pigeon_iq_rec,
#      pigeon_sdr_daemon_g2), OPENDJI_SDR (dir with pigeon_bringup.py), PY (python w/ numpy,
#      matplotlib), OUT (results dir), M1DIR, PINDIR, SEC (default 15), DFLAGS (default --mono).
set -u
TAG="${1:?usage: chan_test.sh TAG MHZ [m1|pin]}"; MHZ="${2:?MHz}"; IMG="${3:-m1}"
HERE="$(cd "$(dirname "$0")" && pwd)"; TOOLS="$HERE/../tools"
: "${BINDIR:?}" "${RAWDIR:?}" "${OPENDJI_SDR:?}" "${PY:?}" "${OUT:?}" "${M1DIR:?}" "${PINDIR:?}"
SEC="${SEC:-15}"; DFLAGS="${DFLAGS---mono}"; mkdir -p "$OUT"
case "$IMG" in
  m1)  CP="$M1DIR/cp_m1_plain.img";    NM="$M1DIR/normal_adb_plain.img";  IN="$M1DIR/info_plain.img" ;;
  pin) CP="$PINDIR/cp_full_plain.img"; NM="$PINDIR/normal_adb_plain.img"; IN="$PINDIR/info_plain.img" ;;
  *) [ -f "$IMG/cp_full_plain.img" ] || { echo "IMG must be m1, pin or a dir with cp_full_plain.img"; exit 2; }
     CP="$IMG/cp_full_plain.img"; NM="$IMG/normal_adb_plain.img"; IN="$IMG/info_plain.img" ;;
esac
alive=$(adb shell '/data/local/tmp/pigeon_adb $(for d in /sys/bus/usb/devices/*; do [ -f "$d/idVendor" ]||continue; [ "$(cat $d/idVendor)" = 2ca3 ]&&[ "$(cat $d/idProduct)" = 5002 ]&&{ printf "/dev/bus/usb/%03d/%03d" "$(cat $d/busnum)" "$(cat $d/devnum)"; break; }; done) "echo alive"' 2>/dev/null | tr -d '\r' | grep -c alive)
if [ "$alive" = 0 ] || [ "$(cat "$OUT/.loaded" 2>/dev/null)" != "$IMG" ]; then
  echo "[loading $IMG image]"
  (cd "$OPENDJI_SDR" && timeout 150 python3 pigeon_bringup.py -s 987654321ABCDEF --keepalive \
     --cp "$CP" --normal "$NM" --info "$IN" 2>&1 | grep -E "online|Traceback|Error" | tail -1)
  echo "$IMG" > "$OUT/.loaded"
fi
SC="$HERE/m1_capture.sh"
echo "== raw IQ ($TAG, $MHZ MHz, $IMG)"
BINDIR="$OUT" RAWDIR="$RAWDIR" NREC=200 timeout 90 bash "$SC" rawgrab "$TAG" 2>&1 | grep -E "bytes=|ERROR"
"$PY" -I "$TOOLS/iq_shape.py" "$OUT/iqraw_$TAG.bin"
"$PY" -I "$TOOLS/iq_cvbs_probe.py" "$OUT/iqraw_$TAG.bin" "$OUT/lines_$TAG.png" 2>&1 | grep -E "line period|strongest"
echo "== decoder ($SEC s, ${DFLAGS:-colour})"
cp "$BINDIR/pigeon_adb" "$BINDIR/pigeon_iq_tx" "$OUT/" 2>/dev/null
BINDIR="$OUT" DAEMON="$RAWDIR/pigeon_sdr_daemon_g2" timeout 60 bash "$SC" deploy 2>&1 | grep -E "ERROR|iq_tx not" ; sleep 1
BINDIR="$OUT" DFLAGS="$DFLAGS" timeout $((SEC + 40)) bash "$SC" grab "$MHZ" "$SEC" 2>&1 | grep -E "^\[pigeon_sdr\] fps|locked=|snr_db=|hsync_score" | tail -4
mv -f "$OUT/sdr-canvas.shm" "$OUT/canvas_$TAG.shm" 2>/dev/null
"$PY" -I "$TOOLS/canvas_to_ppm.py" "$OUT/canvas_$TAG.shm" "$OUT/frame_$TAG.ppm" >/dev/null 2>&1 &&
  sips -s format png "$OUT/frame_$TAG.ppm" --out "$OUT/frame_$TAG.png" >/dev/null 2>&1 && rm -f "$OUT/frame_$TAG.ppm" &&
  echo "frame: $OUT/frame_$TAG.png"
