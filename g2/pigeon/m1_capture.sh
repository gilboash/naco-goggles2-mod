#!/bin/bash
# M1 analog capture driver for G2 fw 10.00.81.97 (receive-only; volatile).
# Assumes pigeon_bringup.py has the Pigeon up at 2ca3:5002 (M1 hook image).
#
#   deploy        push e3t helpers + base64-inject pigeon_iq_tx onto the Pigeon and
#                 start it streaming (no VTX needed; it streams noise until a signal).
#   grab [F] [B]  run pigeon_sdr_daemon --ntsc --freq F(MHz,def 5843=R6) --bench B(s,def 8),
#                 pull sdr-canvas.shm + analog.status to $BINDIR.
#   stop          stop iq_tx + daemon.
#   rawgrab TAG   raw-IQ spectrum capture: kill daemon/iq_tx, inject pigeon_iq_raw
#                 ("raw" mode, 600 x 1.5 ms untouched IQ8 halves), record bulk10 on the
#                 e3t with pigeon_iq_rec, pull to $BINDIR/iqraw_TAG.bin.
#                 Analyse on the Mac with g2/tools/iq_raw_spectrum.py OFF.bin ON.bin.
#
# Env: BINDIR = dir holding pigeon_adb, pigeon_sdr_daemon, pigeon_iq_tx (and where pulls land).
#      RAWDIR = dir holding pigeon_iq_raw + pigeon_iq_rec (default: $BINDIR).
#      DAEMON = daemon binary to push on deploy (default: $BINDIR/pigeon_sdr_daemon);
#               the g2 build from src/daemon adds --mono.
#      DFLAGS = extra daemon flags for grab, e.g. DFLAGS=--mono (luma only).
set -u
BINDIR="${BINDIR:?set BINDIR=dir with pigeon_adb/pigeon_sdr_daemon/pigeon_iq_tx}"
STAGE=/data/local/tmp; ODJI=/data/local/tmp/odji
dev(){ adb shell 'for d in /sys/bus/usb/devices/*; do [ -f "$d/idVendor" ]||continue;
  [ "$(cat $d/idVendor)" = 2ca3 ]&&[ "$(cat $d/idProduct)" = 5002 ]&&{
  printf "/dev/bus/usb/%03d/%03d" "$(cat $d/busnum)" "$(cat $d/devnum)"; break; }; done' | tr -d '\r'; }

case "${1:-}" in
deploy)
  DEV=$(dev); [ -z "$DEV" ] && { echo "ERROR: Pigeon 2ca3:5002 not up (run bringup first)"; exit 1; }
  echo "Pigeon DEV=$DEV"
  adb shell "mkdir -p $ODJI"
  adb push "$BINDIR/pigeon_adb" $STAGE/pigeon_adb >/dev/null
  adb push "${DAEMON:-$BINDIR/pigeon_sdr_daemon}" $STAGE/pigeon_sdr_daemon >/dev/null
  adb shell "chmod 755 $STAGE/pigeon_adb $STAGE/pigeon_sdr_daemon"
  B64=$(base64 -i "$BINDIR/pigeon_iq_tx" | tr -d '\n')
  adb shell "$STAGE/pigeon_adb $DEV 'touch /tmp/pigeon_stop; sleep 0.4; rm -f /tmp/tx.b64 /tmp/pigeon_iq_tx /tmp/pigeon_stop /tmp/iq_tx.log'"
  pos=0; len=${#B64}
  echo "injecting pigeon_iq_tx ($len b64 chars) to Pigeon /tmp ..."
  while [ $pos -lt $len ]; do
    chunk="${B64:$pos:1600}"
    adb shell "$STAGE/pigeon_adb $DEV 'printf %s $chunk >> /tmp/tx.b64'" >/dev/null
    pos=$((pos+1600))
  done
  adb shell "$STAGE/pigeon_adb $DEV 'busybox base64 -d /tmp/tx.b64 > /tmp/pigeon_iq_tx && chmod +x /tmp/pigeon_iq_tx && busybox nohup /tmp/pigeon_iq_tx 120 >/tmp/iq_tx.log 2>&1 </dev/null &'"
  sleep 1.5
  echo "--- iq_tx status on Pigeon ---"
  adb shell "$STAGE/pigeon_adb $DEV 'cat /tmp/iq_tx.log 2>/dev/null; echo ---; ps 2>/dev/null | grep [p]igeon_iq_tx || echo \"(iq_tx not in ps)\"'"
  ;;
grab)
  DEV=$(dev); F="${2:-5843}"; B="${3:-8}"
  adb shell "for p in \$(pidof pigeon_sdr_daemon 2>/dev/null); do kill -9 \$p 2>/dev/null; done"
  echo "pigeon_sdr_daemon --ntsc ${DFLAGS:-} --freq $F --bench $B ..."
  adb shell "$STAGE/pigeon_sdr_daemon --ntsc ${DFLAGS:-} --freq $F --bench $B --dir $ODJI $DEV" 2>&1 | tail -6
  adb pull $ODJI/sdr-canvas.shm "$BINDIR/sdr-canvas.shm" 2>&1 | tail -1
  echo "--- analog.status ---"; adb shell "cat $ODJI/analog.status 2>/dev/null || echo '(none)'"
  ;;
rawgrab)
  TAG="${2:?usage: rawgrab TAG}"; RAWDIR="${RAWDIR:-$BINDIR}"
  DEV=$(dev); [ -z "$DEV" ] && { echo "ERROR: Pigeon 2ca3:5002 not up (run bringup first)"; exit 1; }
  NREC="${NREC:-600}"; [ "$NREC" -gt 600 ] && NREC=600; MAXB=$((NREC * 46112))
  adb shell "for p in \$(pidof pigeon_sdr_daemon pigeon_iq_rec 2>/dev/null); do kill -9 \$p 2>/dev/null; done"
  adb push "$RAWDIR/pigeon_iq_rec" $STAGE/pigeon_iq_rec >/dev/null
  adb shell "chmod 755 $STAGE/pigeon_iq_rec; rm -f $STAGE/iqraw.bin"
  adb shell "$STAGE/pigeon_adb $DEV 'touch /tmp/pigeon_stop; busybox killall pigeon_iq_tx pigeon_iq_raw 2>/dev/null; sleep 0.4; rm -f /tmp/raw.b64 /tmp/pigeon_iq_raw /tmp/pigeon_stop /tmp/iq_raw.log'" >/dev/null 2>&1
  B64=$(base64 -i "$RAWDIR/pigeon_iq_raw" | tr -d '\n'); pos=0; len=${#B64}
  echo "injecting pigeon_iq_raw ($len b64 chars) ..."
  while [ $pos -lt $len ]; do
    adb shell "$STAGE/pigeon_adb $DEV 'printf %s ${B64:$pos:1600} >> /tmp/raw.b64'" >/dev/null
    pos=$((pos+1600))
  done
  adb shell "$STAGE/pigeon_adb $DEV 'busybox base64 -d /tmp/raw.b64 > /tmp/pigeon_iq_raw && chmod +x /tmp/pigeon_iq_raw && busybox nohup /tmp/pigeon_iq_raw raw >/tmp/iq_raw.log 2>&1 </dev/null &'" >/dev/null 2>&1
  sleep 1.5
  echo "recording $NREC records ($MAXB B) on e3t ..."
  adb shell "$STAGE/pigeon_iq_rec $DEV $STAGE/iqraw.bin $MAXB" 2>&1 | tail -2
  adb pull $STAGE/iqraw.bin "$BINDIR/iqraw_$TAG.bin" 2>&1 | tail -1
  adb shell "rm -f $STAGE/iqraw.bin"
  echo "--- iq_raw log on Pigeon ---"
  adb shell "$STAGE/pigeon_adb $DEV 'cat /tmp/iq_raw.log 2>/dev/null'" 2>&1 | tail -3
  ;;
peekdeploy)
  # inject the read-only mailbox client once (from RAWDIR/pigeon_peek)
  DEV=$(dev); [ -z "$DEV" ] && { echo "ERROR: Pigeon not up"; exit 1; }; RAWDIR="${RAWDIR:-$BINDIR}"
  adb shell "$STAGE/pigeon_adb $DEV 'rm -f /tmp/peek.b64 /tmp/pigeon_peek'" >/dev/null 2>&1
  B64=$(base64 -i "$RAWDIR/pigeon_peek" | tr -d '\n'); pos=0; len=${#B64}
  echo "injecting pigeon_peek ($len b64 chars) ..."
  while [ $pos -lt $len ]; do
    adb shell "$STAGE/pigeon_adb $DEV 'printf %s ${B64:$pos:1600} >> /tmp/peek.b64'" >/dev/null
    pos=$((pos+1600))
  done
  adb shell "$STAGE/pigeon_adb $DEV 'busybox base64 -d /tmp/peek.b64 > /tmp/pigeon_peek && chmod +x /tmp/pigeon_peek && echo injected'"
  ;;
peek)
  # read-only: peek ADDR WORDS  (pigeon_peek must already be injected via peekdeploy)
  DEV=$(dev); A="${2:?usage: peek ADDR WORDS}"; N="${3:-4}"
  adb shell "$STAGE/pigeon_adb $DEV '/tmp/pigeon_peek $A $N'"
  ;;
peekdump)
  # read-only: peekdump ADDR WORDS OUTFILE  -> binary dump of words to $BINDIR/OUTFILE
  DEV=$(dev); A="${2:?ADDR}"; N="${3:?WORDS}"; OUT="${4:?OUTFILE}"
  adb shell "$STAGE/pigeon_adb $DEV '/tmp/pigeon_peek $A $N /tmp/pk.bin >/dev/null; busybox base64 /tmp/pk.bin'" 2>/dev/null | tr -d '\r' | base64 -d > "$BINDIR/$OUT" 2>/dev/null
  echo "wrote $BINDIR/$OUT ($(wc -c <"$BINDIR/$OUT") B)"
  ;;
watchdeploy)
  # inject the read-only watch driver (needs the g2 sampler hook image loaded)
  DEV=$(dev); [ -z "$DEV" ] && { echo "ERROR: Pigeon not up"; exit 1; }; RAWDIR="${RAWDIR:-$BINDIR}"
  adb shell "$STAGE/pigeon_adb $DEV 'rm -f /tmp/watch.b64 /tmp/pigeon_watch'" >/dev/null 2>&1
  B64=$(base64 -i "$RAWDIR/pigeon_watch" | tr -d '\n'); pos=0; len=${#B64}
  echo "injecting pigeon_watch ($len b64 chars) ..."
  while [ $pos -lt $len ]; do
    adb shell "$STAGE/pigeon_adb $DEV 'printf %s ${B64:$pos:1600} >> /tmp/watch.b64'" >/dev/null
    pos=$((pos+1600))
  done
  adb shell "$STAGE/pigeon_adb $DEV 'busybox base64 -d /tmp/watch.b64 > /tmp/pigeon_watch && chmod +x /tmp/pigeon_watch && echo injected'"
  ;;
watch)
  # read-only: watch ADDR WORDS HI LO EVERY ROUNDS OUTFILE [MODE] -> $BINDIR/OUTFILE
  #   MODE 0 = strong/dead buckets (default), 1 = event log of every changed word
  DEV=$(dev); A="${2:?ADDR}"; N="${3:?WORDS}"; HI="${4:?HI}"; LO="${5:?LO}"; EV="${6:?EVERY}"; R="${7:?ROUNDS}"; OUT="${8:?OUTFILE}"; MODE="${9:-0}"
  adb shell "$STAGE/pigeon_adb $DEV '/tmp/pigeon_watch $A $N $HI $LO $EV $R /tmp/wt.bin $MODE'" </dev/null | tr -d '\r'
  adb shell "$STAGE/pigeon_adb $DEV 'busybox base64 /tmp/wt.bin'" 2>/dev/null | tr -d '\r' | base64 -d > "$BINDIR/$OUT" 2>/dev/null
  echo "wrote $BINDIR/$OUT ($(wc -c <"$BINDIR/$OUT") B)"
  ;;
live)
  # live MHZ SECS [7m]: run sender + decoder, then stop the sender while the decoder still drains
  # (a sender whose reader is gone blocks in its USB write and never sees /tmp/pigeon_stop).
  # Needs a prior "deploy" (binaries in place). Refuses to run next to another sender.
  DEV=$(dev); [ -z "$DEV" ] && { echo "ERROR: Pigeon 2ca3:5002 not up (run bringup first)"; exit 1; }
  F="${2:-5843}"; B="${3:-10}"; H=""; [ "${4:-}" = 7m ] && H="--7m68"
  pg() { adb shell "$STAGE/pigeon_adb $DEV '$1'" </dev/null 2>&1 | tr -d '\r'; }
  senders() { pg "ps" | awk '/[p]igeon_iq_(tx|raw)/{print $2}'; }
  P=$(senders); [ -n "$P" ] && { echo "ERROR: sender already running: $P"; exit 1; }
  pg "rm -f /tmp/pigeon_stop /tmp/iq_tx.log; busybox nohup /tmp/pigeon_iq_tx 120 ${4:-} >/tmp/iq_tx.log 2>&1 </dev/null &" >/dev/null
  adb shell "$STAGE/pigeon_sdr_daemon --ntsc ${DFLAGS:-} $H --freq $F --bench $((B + 4)) --dir $ODJI $DEV" </dev/null > "$BINDIR/live.log" 2>&1 & W=$!
  sleep "$B"; adb pull $ODJI/sdr-canvas.shm "$BINDIR/sdr-canvas.shm" >/dev/null 2>&1
  pg "tail -1 /tmp/iq_tx.log; touch /tmp/pigeon_stop"; wait $W
  P=$(senders); [ -n "$P" ] && echo "WARNING: sender still running: $P"
  grep -E "fps=" "$BINDIR/live.log" | tail -n +2 | head -n "$B"
  ;;
stop)
  DEV=$(dev)
  adb shell "$STAGE/pigeon_adb $DEV 'touch /tmp/pigeon_stop' 2>/dev/null || true; for p in \$(pidof pigeon_sdr_daemon 2>/dev/null); do kill -9 \$p 2>/dev/null; done; echo stopped"
  ;;
*) echo "usage: BINDIR=<dir> [RAWDIR=<dir>] $0 {deploy|grab [freqMHz] [benchS]|live MHZ SECS [7m]|rawgrab TAG|peekdeploy|peek ADDR WORDS|stop}"; exit 1;;
esac
