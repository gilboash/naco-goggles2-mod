#!/usr/bin/env bash
# Build NACO for the Goggles 2 and put it on the goggles (/data/local/tmp/naco). Starts nothing.
#   build_install.sh OUTDIR IMGDIR   IMGDIR: the tuning image folder (cp_m1_plain.img normal_adb_plain.img info_plain.img SHA256), never in the repo
set -eu
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:?outdir}"; IMG="${2:?image folder}"; S="${SERIAL:-987654321ABCDEF}"; T=/data/local/tmp; D=$T/naco
bash "$H/../tools/is_g2.sh" "$S"
NDK="${NDK:-/usr/local/share/android-ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin}"; CC="$NDK/aarch64-linux-android28-clang"
bash "$H/../pigeon/build_live.sh" "$O" >/dev/null
"$CC" -mcpu=cortex-a55+nodotprod -O3 -Wall -Wno-misleading-indentation -DNACO_VERSION="\"$(cat "$H/../VERSION")\"" -I"$H/../assets" -o "$O/naco_view_g2" "$H/naco_view_g2.c" -ldl -lm
"$CC" -O2 -Wall -Wextra -o "$O/naco_touch_g2" "$H/naco_touch_g2.c"
"$CC" -mcpu=cortex-a55+nodotprod -O2 -Wall -Wextra -o "$O/naco_dvr_g2" "$H/../dvr/naco_dvr_g2.c" -ldl
(cd "$IMG" && shasum -a 256 -c SHA256 >/dev/null)
a() { adb -s "$S" "$@" </dev/null; }
a shell "mkdir -p $D/radio; [ ! -d $D/naco.lock ]" || { echo "NACO is running: stop it first"; exit 1; }
a push "$O/naco_view_g2" "$O/naco_touch_g2" "$O/naco_dvr_g2" "$O/g2_live" "$H/naco_g2.sh" "$H/../assets/naco_logo_540.rgb" $D/ >/dev/null
a push "$O/pigeon_iq_direct" "$O/pigeon_tune" $D/radio/ >/dev/null
a push "$H/../VERSION" $D/NACO_VERSION >/dev/null      # the release number: g2/VERSION, shown on the splash and written to naco.log
[ "$(a shell "cat $D/radio/SHA256 2>/dev/null" | tr -d '\r')" = "$(cat "$IMG/SHA256")" ] || a push "$IMG"/*.img "$IMG/SHA256" "$IMG/tune.bin" $D/radio/ >/dev/null
a shell "cp $T/pigeon_adb $T/die_probe $D/; chmod 755 $D/naco_view_g2 $D/naco_touch_g2 $D/naco_dvr_g2 $D/g2_live $D/pigeon_adb $D/die_probe; cd $D/radio && sha256sum -c SHA256"
