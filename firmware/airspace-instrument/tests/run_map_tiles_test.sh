#!/bin/sh
# AirESP32ace
# Created by VM, November 2026
set -eu
tile_tests="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
tile_test_dir="$(mktemp -d "${TMPDIR:-/tmp}/airspace-map-tiles.XXXXXX")"
trap 'rm -f "$tile_test_dir/map_tiles_test"; rmdir "$tile_test_dir"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$tile_tests/../main" "$tile_tests/map_tiles_test.c" -o "$tile_test_dir/map_tiles_test"
"$tile_test_dir/map_tiles_test"
