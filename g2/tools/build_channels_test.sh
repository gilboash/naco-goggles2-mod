#!/usr/bin/env bash
# Build and run the band/channel test (host). Usage: build_channels_test.sh [out_dir]
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; G2="$(dirname "$HERE")"; OUT="${1:-$(mktemp -d)}"; mkdir -p "$OUT"
"${CC:-cc}" -O1 -g -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -I"$G2/daemon" -o "$OUT/channels_test" "$HERE/channels_test.c"
"$OUT/channels_test" "$G2/../goggles/naco/naco.c"
