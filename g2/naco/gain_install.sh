#!/usr/bin/env bash
# Makes the fixed-gain copies of these goggles' own rf_nvram.bin and puts them beside the radio images; sets which one NACO uses. /cali is only read.
#   gain_install.sh WORKDIR USE LEVEL...     USE: one of the levels, or stock. Never commit WORKDIR.
#   The release setting:  gain_install.sh /tmp/x -50s -50s      (-50s: -50, rows from -40 up at -70; -60s: -60, those rows at -80)
#   With a level in USE it also sets the sender mode the release was flown with (levw), unless SENDER= names another; with stock it takes that file away.
set -eu
H="$(cd "$(dirname "$0")" && pwd)"; W="${1:?workdir}"; U="${2:?level or stock}"; shift 2; S="${SERIAL:-987654321ABCDEF}"; D=/data/local/tmp/naco; C=/cali/sdr/nvram/rf_nvram.bin
bash "$H/../tools/is_g2.sh" "$S"
a() { adb -s "$S" "$@" </dev/null; }; mkdir -p "$W"; a shell "[ ! -d $D/naco.lock ]" || { echo "NACO is running: stop it first"; exit 1; }
a pull $C "$W/rf_nvram.bin" >/dev/null; sum() { shasum -a 256 "$1" | cut -c1-64; }
for l in "$@"; do case "$l" in -50s) v="-50 -40 -70";; -60s) v="-60 -40 -80";; *s) echo "no such split level: $l"; exit 1;; *) v="$l";; esac
  python3 -I "$H/../tools/nvram_gain.py" "$W/rf_nvram.bin" "$W/rf_nvram_$l.bin" $v
  printf '%s  %s\n%s  %s\n' "$(sum "$W/rf_nvram_$l.bin")" "rf_nvram_$l.bin" "$(sum "$W/rf_nvram.bin")" $C > "$W/RFSHA$l"
  a push "$W/rf_nvram_$l.bin" "$W/RFSHA$l" $D/radio/ >/dev/null; a shell "cd $D/radio && sha256sum -c RFSHA$l"; done
a shell "echo $U > $D/naco-gain; echo \"gain setting: \$(cat $D/naco-gain)\""
if [ "$U" = stock ]; then a shell "rm -f $D/naco-sender-mode"; else a shell "echo ${SENDER:-levw} > $D/naco-sender-mode; echo \"sender mode: \$(cat $D/naco-sender-mode)\""; fi
