#!/usr/bin/env bash
# Build the G2 radio backends and the analog core for the device (aarch64, freestanding).
# Produces objects and link-checks two binaries: the vtable link-check and the device
# analog core on the Sparrow2 backend. Nothing here runs a binary; running needs a radio.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; G2="$(dirname "$HERE")"
NDK_BIN="${NDK_BIN:-/usr/local/Caskroom/android-ndk/30/AndroidNDK16248370.app/Contents/NDK/toolchains/llvm/prebuilt/darwin-x86_64/bin}"
CC="${CC:-$NDK_BIN/aarch64-linux-android28-clang}"
OUT="${1:-/tmp/g2-daemon}"
mkdir -p "$OUT"
CF=(-O2 -ffreestanding -fno-stack-protector -Wall -Wextra -I"$HERE" -I"$G2/decoder")

echo "backends..."
"$CC" "${CF[@]}" -c -o "$OUT/backend_sparrow2.o" "$HERE/backend_sparrow2.c"
"$CC" "${CF[@]}" -c -o "$OUT/backend_pigeon.o"   "$HERE/backend_pigeon.c"
echo "decoder + core..."
"$CC" "${CF[@]}" -c -o "$OUT/g3_analog.o"   "$G2/decoder/g3_analog.c"
"$CC" "${CF[@]}" -c -o "$OUT/analog_core.o" "$HERE/analog_core.c"
"$CC" "${CF[@]}" -c -o "$OUT/libc_min.o"    "$HERE/libc_min.c"
"$CC" "${CF[@]}" -c -o "$OUT/core_dev_main.o" "$HERE/core_dev_main.c"

echo "link-check: vtable..."
printf '#include "radio_backend.h"\nextern const radio_backend_t backend_sparrow2,backend_pigeon;\nvoid _start(void){const radio_backend_t*b[]={&backend_sparrow2,&backend_pigeon};volatile int n=0;for(int i=0;i<2;i++)n+=(b[i]->open!=0);(void)n;}\n' > "$OUT/_lt.c"
"$CC" "${CF[@]}" -static -nostdlib -Wl,-e,_start -o "$OUT/_lt" "$OUT/_lt.c" "$OUT/backend_sparrow2.o" "$OUT/backend_pigeon.o"

echo "link-check: device analog core on Sparrow2..."
"$CC" "${CF[@]}" -static -nostdlib -Wl,-e,_start -o "$OUT/g2_core_dev" \
    "$OUT/core_dev_main.o" "$OUT/analog_core.o" "$OUT/g3_analog.o" "$OUT/backend_sparrow2.o" "$OUT/libc_min.o"
echo "OK: $OUT/g2_core_dev ($(wc -c < "$OUT/g2_core_dev") bytes)"
