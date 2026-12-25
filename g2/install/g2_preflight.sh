#!/usr/bin/env bash
# Preflight for building and installing NACO on a DJI Goggles 2. Checks the HOST tools you need to build the package, and
# (with a rooted Goggles 2 attached over adb) the DEVICE state the installer requires. Read-only: it changes nothing.
#
#   g2/install/g2_preflight.sh [NDK_LLVM_BIN_DIR] [--device]
#     NDK_LLVM_BIN_DIR   the Android NDK llvm bin dir (holds aarch64-linux-android28-clang); or set env NDK=...
#     --device           also check the attached goggles (adb root, model, firmware, enforce word, root marker)
#
# Step 0 of docs/G2-INSTALL.md. Exits non-zero if a tool needed to BUILD the package is missing; device findings are advisory.
NDK="${NDK:-}"; DEVICE=0
for a in "$@"; do case "$a" in --device) DEVICE=1 ;; *) [ -d "$a" ] && NDK="$a" ;; esac; done
# common NDK locations if none was given
if [ -z "$NDK" ]; then for d \
    in /usr/local/share/android-ndk/toolchains/llvm/prebuilt/*/bin \
       "$HOME"/Library/Android/sdk/ndk/*/toolchains/llvm/prebuilt/*/bin \
       /usr/local/Caskroom/android-ndk/*/*/toolchains/llvm/prebuilt/*/bin; do
    [ -x "$d/aarch64-linux-android28-clang" ] && { NDK="$d"; break; }; done; fi

PASS=0; WARN=0; FAIL=0
ok()   { printf '  \033[32mOK\033[0m   %s\n' "$1"; PASS=$((PASS+1)); }
warn() { printf '  \033[33mWARN\033[0m %s\n' "$1"; WARN=$((WARN+1)); }
bad()  { printf '  \033[31mFAIL\033[0m %s\n' "$1"; FAIL=$((FAIL+1)); }
have() { command -v "$1" >/dev/null 2>&1; }

echo "== host build tools =="
if [ -n "$NDK" ] && [ -x "$NDK/aarch64-linux-android28-clang" ]; then ok "Android NDK: $NDK"; else bad "Android NDK llvm bin not found (pass it as an argument or set NDK=...; need aarch64-linux-android28-clang)"; fi
have arm-none-eabi-gcc && ok "arm-none-eabi-gcc ($(arm-none-eabi-gcc -dumpversion 2>/dev/null))" || bad "arm-none-eabi-gcc missing (radio programs pigeon_iq_direct / pigeon_tune)"
have node && ok "node ($(node -v 2>/dev/null))" || bad "node missing (builds the browser installer script; or skip the web installer)"
have npm  && ok "npm ($(npm -v 2>/dev/null))"   || warn "npm missing (needed once: cd g2/web && npm ci)"
have python3 && ok "python3 ($(python3 -V 2>&1 | awk '{print $2}'))" || bad "python3 missing (image bake tools)"
have git && ok "git" || bad "git missing (source tarball in the package)"
have zip && ok "zip" || bad "zip missing (packages the release)"
have adb && ok "adb ($(adb version 2>/dev/null | head -1))" || warn "adb missing (needed for the terminal installer and for --device checks)"
have shasum || have sha256sum && ok "sha256 tool present" || warn "no shasum/sha256sum (image + package verification)"

if [ "$DEVICE" = 1 ]; then
    echo; echo "== attached Goggles 2 =="
    if ! have adb; then bad "adb not installed; cannot check the device"; else
        if ! adb get-state >/dev/null 2>&1; then warn "no device over adb (is it plugged in and booted rooted? PID 2ca3:0021)"; else
            uid=$(adb shell id -u 2>/dev/null | tr -d '\r')
            [ "$uid" = 0 ] && ok "adb shell is root" || bad "adb shell is not root (uid=$uid): NACO needs a rooted Goggles 2"
            dev=$(adb shell getprop ro.product.device 2>/dev/null | tr -d '\r')
            [ "$dev" = e3t_zv900 ] && ok "model: $dev (Goggles 2)" || bad "model is '$dev', not e3t_zv900 (not a Goggles 2)"
            bld=$(adb shell getprop ro.dji.build.version 2>/dev/null | tr -d '\r')
            [ "$bld" = 10.00.81.97 ] && ok "firmware: $bld (V01.14)" || warn "firmware is '$bld', not 10.00.81.97 \u2014 the radio offsets and enforce address are firmware-specific (see G2-INSTALL.md 'Other firmware')"
            enf=$(adb shell "/sbin/busybox devmem 0x12c85b4 32 2>/dev/null || busybox devmem 0x12c85b4 32" 2>/dev/null | tr -d '\r')
            case "$enf" in 0x00000001) ok "enforce word 0x12c85b4 = $enf (enforcing; installer will switch permissive this boot)";;
                0x00000000) ok "enforce word 0x12c85b4 = $enf (already permissive)";;
                *) bad "enforce word 0x12c85b4 = '$enf' (expected 0x00000001/0x00000000): NOT the firmware this was verified on \u2014 do not install";; esac
            mk=$(adb shell "ls /data/enable_uvc 2>/dev/null" | tr -d '\r')
            [ -n "$mk" ] && ok "root marker /data/enable_uvc present (rode the OTA)" || warn "root marker /data/enable_uvc not found (root may not survive a reboot; see G2-ROOT-AND-UPGRADE.md)"
        fi
    fi
fi

echo; echo "summary: $PASS ok, $WARN warn, $FAIL fail"
[ "$FAIL" = 0 ] || { echo "fix the FAILs above before building (see docs/G2-INSTALL.md)."; exit 1; }
echo "host is ready to build: see docs/G2-INSTALL.md."
