#!/bin/bash
# Full firmware backup of a (rooted) DJI Goggles 2 over adb, with hash verification.
# Pulls the 19 firmware partitions (not userdata/media/cache) and checks that each
# device sha256 == local sha256. Output is DJI firmware -> keep it OUT of the repo
# (default OUTDIR is under ~/Documents/goggles-backups, which is git-ignored).
#
# Method note: toybox `dd bs=1M` fails ("illegal number"); `cat` is binary-clean.
#
# Usage: backup_fw.sh [label]      e.g.  backup_fw.sh 81097
set -u
LABEL="${1:-fw}"
STAMP=$(date +%Y%m%d-%H%M)
OUT="${GOGGLES_BACKUP_DIR:-$HOME/Documents/goggles-backups}/full-${LABEL}-${STAMP}"
mkdir -p "$OUT"; MAN="$OUT/MANIFEST.txt"; : > "$MAN"

PARTS="gpt env panic factory cali meta_raw scp scp_2 tos tos_2 \
normal normal_2 system system_2 vendor vendor_2 factory_raw cali_raw1 cali_raw2"

ok=0; fail=0
for p in $PARTS; do
  echo ">>> $p"
  devsha=$(adb shell "sha256sum /dev/block/by-name/$p 2>/dev/null" | awk 'NR==1{print $1}')
  adb exec-out "cat /dev/block/by-name/$p" > "$OUT/$p.img"
  sz=$(stat -f %z "$OUT/$p.img" 2>/dev/null || stat -c %s "$OUT/$p.img")
  locsha=$(shasum -a 256 "$OUT/$p.img" | awk '{print $1}')
  if [ -n "$devsha" ] && [ "$devsha" = "$locsha" ]; then
    echo "OK  $p  ${sz}B  dev=$devsha  loc=$locsha" | tee -a "$MAN"; ok=$((ok+1))
  else
    echo "FAIL  $p  ${sz}B  dev=$devsha  loc=$locsha" | tee -a "$MAN"; fail=$((fail+1))
  fi
done
echo "DONE ok=$ok fail=$fail $(date)" | tee -a "$MAN"
echo "OUT=$OUT"; du -sh "$OUT"
