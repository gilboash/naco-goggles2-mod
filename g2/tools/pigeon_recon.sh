#!/usr/bin/env bash
# pigeon_recon.sh — READ-ONLY recon of the Pigeon radio on a rooted G2 (V01.05).
#
# Receive-only, no writes to the goggles, no guessed radio commands. It only
# reads sysfs/procfs and copies the plaintext radio UART logs to the host for
# offline analysis. Nothing here is persistent; a reboot changes nothing.
#
# It does NOT change SELinux, does NOT open the USB endpoints, and does NOT
# flash anything. Opening the Pigeon bulk node needs a permitted domain (see
# docs/G2-PORT-PLAN.md Step 2) and is a separate, approved step.
#
# Usage: g2/tools/pigeon_recon.sh [outdir]   (default outdir: ./g2-recon-<ts>)
set -u
ADB=${ADB:-adb}
OUT=${1:-"./g2-recon-$(date +%Y%m%d-%H%M%S)"}
mkdir -p "$OUT"

sh() { $ADB shell "$@" 2>&1; }

have_dev() { $ADB devices | awk 'NR>1 && $2=="device"{f=1} END{exit f?0:1}'; }
if ! have_dev; then echo "no adb device (need rooted G2 on V01.05)"; exit 1; fi

echo "== identity ==" | tee "$OUT/00-identity.txt"
sh 'id; getprop ro.dji.build.version; getprop ro.build.display.id; getprop ro.boot.slot_suffix; cat /proc/cmdline' | tee -a "$OUT/00-identity.txt"

echo "== pigeon USB enumeration ==" | tee "$OUT/01-usb.txt"
sh 'for d in /sys/bus/usb/devices/*; do [ -f $d/idVendor ] || continue; v=$(cat $d/idVendor); [ "$v" = 2ca3 ] || continue;
      echo "DEV $(basename $d) $v:$(cat $d/idProduct) $(cat $d/product 2>/dev/null) speed=$(cat $d/speed 2>/dev/null)";
      for i in $d:*; do [ -d "$i" ] || continue;
        echo "  IFACE $(basename $i) class=$(cat $i/bInterfaceClass 2>/dev/null) sub=$(cat $i/bInterfaceSubClass 2>/dev/null) proto=$(cat $i/bInterfaceProtocol 2>/dev/null) drv=$(basename $(readlink $i/driver 2>/dev/null) 2>/dev/null)";
        for e in $i/ep_*; do [ -d "$e" ] || continue;
          echo "    EP $(basename $e) type=$(cat $e/type 2>/dev/null) dir=$(cat $e/direction 2>/dev/null) maxpkt=$(cat $e/wMaxPacketSize 2>/dev/null)"; done;
      done; done' | tee -a "$OUT/01-usb.txt"

echo "== radio-facing processes + their maps/fds (for mmap'd /dev regions) ==" | tee "$OUT/02-procs.txt"
sh 'for p in $(ls /proc | grep -E "^[0-9]+$"); do
      c=$(cat /proc/$p/cmdline 2>/dev/null | tr "\0" " ");
      case "$c" in *sdr*|*pigeon*|*radio*|*rf*|*modem*|*dji_sdrs*|*dji_network*)
        echo "PID $p: $c";
        grep -E "/dev|mmap|pigeon|sdr|0x" /proc/$p/maps 2>/dev/null | grep -i -E "/dev|pigeon|sdr" | head -20;
        ls -l /proc/$p/fd 2>/dev/null | grep -i -E "/dev|usb|pigeon|sdr" | head -20;
      ;; esac; done' | tee -a "$OUT/02-procs.txt"

echo "== /dev radio-ish nodes (names only; su can't open the bulk node) ==" | tee "$OUT/03-dev.txt"
sh 'ls -l /dev 2>/dev/null | grep -i -E "pigeon|sdr|rf|dsp|rta|ipc|icc|modem|shm|mem" ' | tee -a "$OUT/03-dev.txt"

echo "== blackbox / radio UART logs (copy for offline mining) ==" | tee "$OUT/04-logs-index.txt"
sh 'ls -la /blackbox 2>/dev/null; echo "---"; find /blackbox -maxdepth 3 -type f \( -iname "*uart*" -o -iname "*sdr*" -o -iname "*pigeon*" -o -iname "*rf*" -o -iname "*.log" \) 2>/dev/null | head -80' | tee -a "$OUT/04-logs-index.txt"
mkdir -p "$OUT/logs"
for f in $(sh 'find /blackbox -maxdepth 3 -type f \( -iname "*uart*" -o -iname "*sdr*" -o -iname "*pigeon*" \) 2>/dev/null' | tr -d '\r'); do
  [ -n "$f" ] || continue
  base=$(echo "$f" | tr '/' '_')
  $ADB pull "$f" "$OUT/logs/$base" >/dev/null 2>&1 && echo "pulled $f"
done

echo "== partitions (names + sizes, read-only) ==" | tee "$OUT/05-parts.txt"
sh 'ls /dev/block/by-name 2>/dev/null | tr "\n" " "; echo' | tee -a "$OUT/05-parts.txt"

echo
echo "recon written to $OUT"
echo "next: mine $OUT/logs for an arm/capture opcode and any RAM base / ring / mmap;"
echo "      and decide option A (host-readable buffer) vs option B (Pigeon hook)."
