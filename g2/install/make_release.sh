#!/bin/sh
# Build the NACO G2 package: dist/naco-g2-<version>.zip, in the SAME format as the G3 package
# (goggles/install/make_release.sh): prebuilt binaries + browser installer + adb installer + README + licences + source.
#
# Usage:  g2/install/make_release.sh [--self-contained] NDK_LLVM_BIN_DIR
#   env PIGEON_ADB=/abs/path/to/pigeon_adb   (default: g2/install/prebuilt/pigeon_adb if present)
#   needs on the host: the Android NDK llvm bin dir (aarch64-linux-android28-clang), arm-none-eabi-gcc, node (for the web script), python3.
#
# TWO PACKAGE KINDS:
#   (default)          SHAREABLE - NO DJI firmware. The radio images (cp_m1_plain.img / normal_adb_plain.img /
#                      info_plain.img / tune.bin) are DJI firmware and are NEVER included; the installer gets them
#                      from the user (their own goggles) at install time. Safe to hand to anyone.
#   --self-contained   PRIVATE BACKUP - also bundles the radio images from g2/install/images into bin/radio, so a fresh
#                      clone can flash with no external folder. The result CONTAINS DJI FIRMWARE: for your own device
#                      and private storage only - NEVER share it or publish it anywhere.
set -e
SELF=0; NDK=""
for a in "$@"; do case "$a" in --self-contained) SELF=1 ;; *) [ -z "$NDK" ] && NDK="$a" ;; esac; done
export NDK
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
G="$HERE/g2"; I="$G/install"; WEB="$G/web"
PIGEON_ADB="${PIGEON_ADB:-$I/prebuilt/pigeon_adb}"
IMGSRC="$I/images"
[ -n "$NDK" ] && [ -x "$NDK/aarch64-linux-android28-clang" ] || { echo "usage: $0 [--self-contained] NDK_LLVM_BIN_DIR   (the folder holding aarch64-linux-android28-clang)"; exit 1; }
command -v arm-none-eabi-gcc >/dev/null || { echo "arm-none-eabi-gcc not found (needed for the radio programs)"; exit 1; }
[ -f "$PIGEON_ADB" ] || { echo "pigeon_adb not found at $PIGEON_ADB (set PIGEON_ADB=/abs/path, or capture it from your device into g2/install/prebuilt/ - see g2/install/prebuilt/README.md)"; exit 1; }
[ "$SELF" = 1 ] && { [ -f "$IMGSRC/SHA256" ] || { echo "--self-contained needs the radio images at $IMGSRC (cp_m1_plain.img normal_adb_plain.img info_plain.img tune.bin SHA256)"; exit 1; }; }
CC="$NDK/aarch64-linux-android28-clang"
cd "$HERE"
VER="$(cat "$G/VERSION")+$(git rev-parse --short HEAD)"      # version lives in g2/VERSION; shown on the splash
[ -z "$(git status --porcelain g2 third_party)" ] || echo "[!] warning: uncommitted changes in g2/ third_party/ (the source tarball is HEAD)"

OUT="$HERE/build/g2rel"; rm -rf "$OUT"; mkdir -p "$OUT"
echo "[*] building on-device binaries..."
# receiver + radio programs (g2_live, pigeon_iq_direct, pigeon_tune) via the live build
sh "$G/pigeon/build_live.sh" "$OUT" >/dev/null
# viewer, touch listener, recorder (same flags as naco/build_install.sh)
"$CC" -mcpu=cortex-a55+nodotprod -O3 -Wall -Wno-misleading-indentation -DNACO_VERSION="\"$(cat "$G/VERSION")\"" -I"$HERE/g2/assets" -o "$OUT/naco_view_g2" "$G/naco/naco_view_g2.c" -ldl -lm
"$CC" -O2 -Wall -Wextra -o "$OUT/naco_touch_g2" "$G/naco/naco_touch_g2.c"
"$CC" -mcpu=cortex-a55+nodotprod -O2 -Wall -Wextra -o "$OUT/naco_dvr_g2" "$G/dvr/naco_dvr_g2.c" -ldl
# the no-PC touch watcher
"$CC" -O2 -Wall -I "$G/naco" -o "$OUT/naco_keywatch_g2" "$G/naco/boot/naco_keywatch_g2.c"
# die_probe (OpenDJI, MIT) built from source, like the G3 package
"$NDK/clang" --target=aarch64-linux-gnu -mcpu=cortex-a53 -O2 -Wall -Wextra -fno-stack-protector -nostdlib -nostdinc -fno-builtin -static -fuse-ld=lld -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096 -o "$OUT/die_probe" "$HERE/third_party/opendji/sdr/die-usb/die_probe.c"

# ---- assemble the package folder ----
P="$HERE/dist/naco-g2-$VER"; rm -rf "$P" "$P.zip"; mkdir -p "$P/bin" "$P/LICENSES"
echo "[*] assembling $P ..."
# bin/: NACO's own GPL/MIT code (radio images are added below only with --self-contained)
cp "$OUT/g2_live" "$OUT/naco_view_g2" "$OUT/naco_touch_g2" "$OUT/naco_dvr_g2" "$OUT/naco_keywatch_g2" "$OUT/die_probe" "$P/bin/"
cp "$OUT/pigeon_iq_direct" "$OUT/pigeon_tune" "$P/bin/"
cp "$PIGEON_ADB" "$P/bin/pigeon_adb"
# --self-contained: bundle YOUR radio images (DJI firmware) so a clone flashes with no external folder. NEVER share this package.
if [ "$SELF" = 1 ]; then
    ( cd "$IMGSRC" && { shasum -a 256 -c SHA256 >/dev/null 2>&1 || sha256sum -c SHA256 >/dev/null 2>&1; } ) || { echo "images in $IMGSRC do not match their SHA256"; exit 1; }
    mkdir -p "$P/bin/radio"
    cp "$IMGSRC/cp_m1_plain.img" "$IMGSRC/normal_adb_plain.img" "$IMGSRC/info_plain.img" "$IMGSRC/tune.bin" "$IMGSRC/SHA256" "$P/bin/radio/"
fi
cp "$G/naco/naco_g2.sh" "$G/naco/boot/naco.rc" "$P/bin/"
cp "$HERE/g2/assets/naco_logo_540.rgb" "$P/bin/"
cp "$I/naco_uninstall_g2.sh" "$P/bin/"
cp "$G/tools/nvram_gain.py" "$P/bin/"       # receive-gain hold for the adb installer (the browser installer ports this to JS)
cp "$G/tools/is_g2.sh" "$P/bin/"            # the adb installer checks this is a Goggles 2 (the G3 shares the adb serial)
# the adb installer
cp "$I/release/install.sh" "$P/"; chmod +x "$P/install.sh"
# the browser installer (WebUSB): build its script with node, then copy the static page + servers
sh "$WEB/build.sh" >/dev/null 2>&1 || { echo "web installer build failed (needs node: cd g2/web && npm ci)"; exit 1; }
cp "$WEB/install.html" "$WEB/install-web.js" "$WEB/install-web.sh" "$WEB/install-web.ps1" "$WEB/install-web.bat" "$P/"; chmod +x "$P/install-web.sh"
echo "$VER" > "$P/VERSION"
cp "$I/release/README.md" "$P/README.md"
# licences
cp "$HERE/LICENSE" "$P/LICENSES/GPL-3.0.txt"
cp "$WEB/node_modules/@yume-chan/adb/LICENSE" "$P/LICENSES/MIT-Tango.txt"      # ADB over WebUSB in install-web.js
cp "$HERE/third_party/opendji/LICENSE" "$P/LICENSES/MIT-OpenDJI.txt"
cp "$HERE/third_party/opendji-analog/LICENSE" "$P/LICENSES/MIT-OpenDJI-Analog.txt"
# full source for the GPL binaries. .gitattributes marks g2/install/images and g2/install/prebuilt export-ignore,
# so the DJI firmware committed for private backup never enters this source tarball (even in --self-contained builds).
git archive --format=tar.gz -o "$P/source.tar.gz" HEAD g2 third_party
( cd "$P" && find . -type f ! -name SHA256SUMS | sort | xargs shasum -a 256 > SHA256SUMS )
( cd "$HERE/dist" && zip -qr "naco-g2-$VER.zip" "naco-g2-$VER" )
echo "built $P.zip"; ls -l "$P.zip"; echo "--- contents ---"; ( cd "$P" && find . -type f | sort )
echo
if [ "$SELF" = 1 ]; then
    echo "NOTE: this is a SELF-CONTAINED package - it CONTAINS YOUR DJI radio images (bin/radio). install.sh uses them"
    echo "automatically. For your own device and private storage only: NEVER share or publish this zip."
else
    echo "NOTE: no radio images are in this package (DJI firmware); it is safe to share. A live picture needs the user's own"
    echo "images: the browser installer's 'Load radio images' step, or  ./install.sh --images DIR  pointing at their own folder."
    echo "To build a private package that bundles your images instead, re-run with:  make_release.sh --self-contained <NDK>"
fi
