#!/usr/bin/env bash
# The goggles' receiver on the Mac, for recordings: build_live_mac.sh OUTFILE, then OUTFILE --file REC --fast --canvas FILE --shots P F S N
set -eu
H="$(cd "$(dirname "$0")/.." && pwd)"
cc -arch arm64 -O3 -w -include "$H/tools/mac_compat.h" -o "$1" "$H/pigeon/src/daemon/g2_live.c" "$H/decoder/g3_analog.c" -lm
