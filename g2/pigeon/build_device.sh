#!/usr/bin/env bash
# Build the Pigeon AP0 ARMv7 freestanding feeder (receive-only, no TX).
# Produces a tiny static ELF to inject into the Pigeon's /tmp via pigeon_adb.
# Needs arm-none-eabi-gcc. NOT run here; the Pigeon runs it after a volatile bringup.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${1:-/tmp/g2-pigeon}"
CC="${CC:-arm-none-eabi-gcc}"
LIBGCC="$("$CC" -print-libgcc-file-name 2>/dev/null || true)"
mkdir -p "$OUT"
FLAGS="-marm -march=armv7-a -mfloat-abi=soft -ffreestanding -nostdlib -nostartfiles \
  -static -Os -Wall -Wl,--build-id=none -Wl,-T,$HERE/pigeon_freestanding.lds"
echo "building pigeon_iq_tx (ARMv7 freestanding; has the g2 raw16 mode)..."
"$CC" $FLAGS "$HERE/pigeon_iq_tx.c" $LIBGCC -o "$OUT/pigeon_iq_tx"
echo "built $OUT/pigeon_iq_tx ($(wc -c <"$OUT/pigeon_iq_tx") bytes)"
echo "run on Pigeon:  /tmp/pigeon_iq_tx raw16   (ship raw 2x2 int16 RXDFE snapshots)"
