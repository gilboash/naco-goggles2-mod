#!/usr/bin/env bash
# Puts this version of NACO on the goggles, keeping the one that is there in was-VERSION. Stops before changing anything unless that copy is
# complete. Starts nothing.   upgrade.sh OUTDIR IMGDIR     (as build_install.sh)
# Undo: adb shell "cp -p /data/local/tmp/naco/was-VERSION/* /data/local/tmp/naco/" (radio/ in it likewise)
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:?outdir}"; IMG="${2:?image folder}"; S="${SERIAL:-987654321ABCDEF}"; D=/data/local/tmp/naco
bash "$H/../tools/is_g2.sh" "$S"
a() { adb -s "$S" "$@" </dev/null; }; sh_() { a shell "$1" | tr -d '\r'; }
F="NACO_VERSION naco_g2.sh g2_live naco_view_g2 naco_touch_g2 naco_dvr_g2 pigeon_adb die_probe radio/pigeon_iq_direct radio/pigeon_tune"
[ "$(sh_ "[ -d $D/naco.lock ] && echo yes || echo no")" = no ] || { echo "NACO is running (or no answer): nothing changed"; exit 1; }
OLD="$(sh_ "cut -d' ' -f1 $D/NACO_VERSION")"; case "$OLD" in [0-9]*.[0-9]*) ;; *) echo "version on the goggles not readable: nothing changed"; exit 1;; esac
NEW="$(cat "$H/../VERSION")"; [ "$OLD" != "$NEW" ] || { echo "$NEW is already there"; exit 0; }
sh_ "mkdir -p $D/was-$OLD/radio && cd $D && for f in $F; do cp -p \$f was-$OLD/\$f || echo FAILED \$f; done"
A="$(sh_ "cd $D && md5sum $F")"; B="$(sh_ "cd $D/was-$OLD && md5sum $F")"
[ "$A" = "$B" ] && [ "$(echo "$B" | grep -c '^[0-9a-f]\{32\}  ')" = "$(echo $F | wc -w | tr -d ' ')" ] || { echo "the copy of $OLD is not complete: nothing changed"; exit 1; }
echo "$OLD kept in was-$OLD, checked"
bash "$H/build_install.sh" "$O" "$IMG" | grep -v ': OK$' || true
for p in "$O/g2_live:g2_live" "$H/naco_g2.sh:naco_g2.sh" "$O/naco_view_g2:naco_view_g2" "$O/naco_touch_g2:naco_touch_g2" "$O/naco_dvr_g2:naco_dvr_g2" "$O/pigeon_iq_direct:radio/pigeon_iq_direct" "$O/pigeon_tune:radio/pigeon_tune" "$H/../VERSION:NACO_VERSION"; do
    [ "$(md5 -q "${p%%:*}")" = "$(sh_ "md5sum $D/${p##*:}" | cut -c1-32)" ] || { echo "${p##*:} DID NOT ARRIVE WHOLE: go back with was-$OLD"; exit 1; }; done
echo "installed $NEW, checked; gain $(sh_ "cat $D/naco-gain"), sender $(sh_ "cat $D/naco-sender-mode")"
