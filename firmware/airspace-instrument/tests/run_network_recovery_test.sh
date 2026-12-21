#!/bin/sh
# AirESP32ace
# Created by VM, August 2026
set -eu
test_dir="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
build_dir="$(mktemp -d "${TMPDIR:-/tmp}/ares-network.XXXXXX")"

# Use the actual event, recovery, retry and sleep paths. Omit IDF startup,
# credentials and clock setup; the fixture supplies the station and fake time.
sed -E '
  /^#include/d
  /^static void (log_heap|initialise_static_status|update_local_time|time_sync_cb|start_sntp_once|connect_if_configured|network_task)\(/,/^}/d
  /^void app_network_(start|apply_config)\(/,/^}/d
' "$test_dir/../main/network.c" > "$build_dir/network_under_test.inc"
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$build_dir" -I"$test_dir/../main" "$test_dir/network_recovery_test.c" -o "$build_dir/network"
"$build_dir/network"

# Drive the production scheduler and per-source retry decision with synthetic
# provider results. Reconnect even when no offline loop iteration was observed.
sed -nE '
  /^#define (AIRCRAFT_(ERROR_RETRY|FALLBACK_REFRESH|REFRESH)_MS|DATA_REFRESH_MS) /p
  /^static bool ticks_due\(/,/^}/p
  /^static TickType_t ticks_until\(/,/^}/p
  /^typedef enum \{ FETCH_WEATHER/p
  /^static bool fetch_one_source\(/,/^}/p
  /^static void data_task\(/,/^}/p
' "$test_dir/../main/data.c" > "$build_dir/scheduler_under_test.inc"
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$build_dir" -I"$test_dir/../main" "$test_dir/reconnect_scheduler_test.c" -o "$build_dir/scheduler"
"$build_dir/scheduler"
