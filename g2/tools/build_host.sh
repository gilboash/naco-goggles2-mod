#!/usr/bin/env bash
# Build the g2 offline harness on the host (arm64 Mac: NEON is native).
# No device needed. Proves the decode -> canvas half of the port.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
G2="$(cd "$HERE/.." && pwd)"
OUT="${1:-/tmp/g2-host}"
mkdir -p "$OUT"
CC="${CC:-cc}"
CFLAGS="-O2 -I$G2/decoder -I$G2/daemon -Wall"

echo "building g2_replay (decoder + canvas)..."
"$CC" $CFLAGS -o "$OUT/g2_replay" "$HERE/g2_replay.c" "$G2/decoder/g3_analog.c"
echo "built $OUT/g2_replay"
echo
echo "run:  $OUT/g2_replay <out_dir> <capture.bin> [...]"
echo "      G3_FM=1 to model the radio FM hook on raw I/Q captures"
echo "      G3_FM=2 for recorded .fm8 fields"
echo "each capture -> <out_dir>/fNNN.ppm (view) + fNNN.canvas (the IPC artifact)"
