#!/usr/bin/env bash
# True only if the goggles SERIAL on adb are Goggles 2. Goggles 3 show the same serial number, but name their model in adb's own list: those are
# refused without running anything on them. Goggles 2 name none there, so only then the model is read from the goggles (getprop, nothing else).
# With a Goggles 3 on adb as well: give the USB port that adb devices -l shows for the Goggles 2 (0-1.1.2), here and as SERIAL to the installers.
S="${1:-987654321ABCDEF}"; L="$(adb devices -l </dev/null | grep -F -w -- "$S" || true)"
no() { echo "not (only) a Goggles 2 on adb, nothing done: ${L:-no goggles}$1" >&2; exit 1; }
[ "$(printf '%s\n' "$L" | grep -c .)" = 1 ] && printf '%s\n' "$L" | grep -q '[[:space:]]device ' || no
case "$L" in *device:e3t_zv900\ *|*device:e3t_zv900) exit 0;; *product:*|*model:*|*device:*) no;; esac
P="$(adb -s "$S" shell getprop ro.product.device </dev/null 2>/dev/null | tr -d '\r')"; [ "$P" = e3t_zv900 ] || no " (says: $P)"
