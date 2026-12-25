#!/usr/bin/env bash
# Build the live receiver: g2_live (goggles, Android arm64) and pigeon_iq_direct, pigeon_tune (radio, ARMv7). usage: build_live.sh OUTDIR
set -eu
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:?outdir}"; mkdir -p "$O"
NDK="${NDK:-/usr/local/share/android-ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin}"; A=arm-none-eabi
"$NDK/aarch64-linux-android28-clang" -mcpu=cortex-a55+nodotprod -O3 -Wno-unused-function -o "$O/g2_live" "$H/src/daemon/g2_live.c" "$H/../decoder/g3_analog.c" -lm
"$NDK/aarch64-linux-android28-clang" -mcpu=cortex-a55+nodotprod -O3 -Wall -Wextra -o "$O/g2_view" "$H/src/daemon/g2_view.c" -ldl
F="-marm -O2 -ffreestanding -nostdlib -static -fno-builtin -Wl,-Ttext=0x10000"
$A-gcc -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=softfp $F -o "$O/pigeon_iq_direct" "$H/src/pigeon_iq_direct.c" 2>/dev/null
$A-gcc -mcpu=cortex-a7 -mfloat-abi=soft $F -o "$O/pigeon_tune" "$H/src/pigeon_tune.c" "$($A-gcc -mcpu=cortex-a7 -print-libgcc-file-name)" 2>/dev/null
$A-strip "$O/pigeon_iq_direct" "$O/pigeon_tune"; ls -l "$O"
