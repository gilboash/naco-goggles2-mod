#!/bin/bash
# link_probe.sh — sample the radio's DJI-link state over time (read-only).
# Prereq: volatile hook image up (2ca3:5002) and pigeon_peek injected (m1_capture.sh peekdeploy).
#   link_probe.sh watch SECONDS    print cp_state + HLC state byte (0x1085FBCC) for SECONDS
set -u
SERIAL=987654321ABCDEF
dev(){ adb -s $SERIAL shell 'for d in /sys/bus/usb/devices/*; do [ -f "$d/idVendor" ]||continue;
  [ "$(cat $d/idVendor)" = 2ca3 ]&&[ "$(cat $d/idProduct)" = 5002 ]&&{
  printf "/dev/bus/usb/%03d/%03d" "$(cat $d/busnum)" "$(cat $d/devnum)"; break; }; done' </dev/null | tr -d '\r'; }

SECS="${2:-30}"
DEV=$(dev); [ -z "$DEV" ] && { echo "Pigeon not up (run bringup first)"; exit 1; }
P="/data/local/tmp/pigeon_adb $DEV"
echo "sampling cp_state + HLC byte for ${SECS}s:"
end=$(( $(date +%s) + SECS ))
while [ "$(date +%s)" -lt "$end" ]; do
  t=$(date +%H:%M:%S)
  cps=$(adb -s $SERIAL shell "$P 'modem_info.sh cps | head -1'" </dev/null 2>/dev/null | tr -d '\r')
  hlc=$(adb -s $SERIAL shell "$P '/tmp/pigeon_peek 0x1085FBCC 1'" </dev/null 2>/dev/null | tr -d '\r' | tail -1)
  echo "  $t  cps=[$cps]  $hlc"
done
