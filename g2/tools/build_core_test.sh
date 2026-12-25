#!/usr/bin/env bash
# Build the radio-agnostic core test (host). Usage: build_core_test.sh [out_dir]
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; G2="$(dirname "$HERE")"
OUT="${1:-/tmp/g2-core}"; CC="${CC:-cc}"
mkdir -p "$OUT"
"$CC" -O2 -Wall -Wextra -I"$G2/decoder" -I"$G2/daemon" -o "$OUT/g2_core_test" \
    "$HERE/g2_core_test.c" "$G2/daemon/analog_core.c" "$G2/daemon/backend_replay.c" "$G2/decoder/g3_analog.c"
echo "built $OUT/g2_core_test"
