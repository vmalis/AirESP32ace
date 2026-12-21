#!/bin/sh
# AirESP32ace
# Created by VM, December 2026
set -eu
base="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
json="${IDF_PATH:-$base/../../tools/esp-idf}/components/json/cJSON"
work="$(mktemp -d "${TMPDIR:-/tmp}/ares-feed.XXXXXX")"
# Use the production parsers, ranking and fallback policy with synthetic HTTP.
awk '
  /^static .*;$/ {next}
  /^#define (FETCH_AIRCRAFT_MAX|AIRCRAFT_|STATUTE_MI_PER_LAT_DEG)/ {print}
  /^static .* (copy_string|copy_icao_type_designator|json_int|trim_callsign|deg_to_rad|rad_to_deg|distance_nm|bearing_deg)\(/ {copy=1}
  /^static const .*\*(object_item|json_string)\(/ {copy=1}
  /^static int compare_aircraft_by_distance\(/,/^static void insert_aircraft_candidate\(/ {copy=1}
  /^static (bool publish_aircraft_candidates|double json_flexible_number|bool fetch_aircraft_airplanes_live|bool fetch_aircraft)\(/ {copy=1}
  copy {print}
  /^}/ {copy=0}
' "$base/main/data.c" > "$work/feed.inc"
cc -std=c11 -Wno-deprecated-declarations -fsanitize=address,undefined -I"$json" -c "$json/cJSON.c" -o "$work/json.o"
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$base/main" -I"$json" -I"$work" \
    "$base/tests/radar_feed_test.c" "$base/main/aircraft_type_registry.c" "$work/json.o" -lm -o "$work/test"
"$work/test"
