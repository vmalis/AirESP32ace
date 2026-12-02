#!/bin/sh
# AirESP32ace
# Created by VM, August 2026
set -eu
tracker_root="$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)"
tracker_json="${IDF_PATH:-$tracker_root/tools/esp-idf}/components/json/cJSON"
tracker_test_dir="$(mktemp -d "${TMPDIR:-/tmp}/airspace-tracker-test.XXXXXX")"
cc -std=c11 -Wno-deprecated-declarations -fsanitize=address,undefined \
  -I"$tracker_json" -c "$tracker_json/cJSON.c" -o "$tracker_test_dir/cJSON.o"
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$tracker_root/firmware/airspace-instrument/main" -I"$tracker_json" \
  "$tracker_root/firmware/airspace-instrument/main/tracker_policy.c" \
  "$tracker_root/firmware/airspace-instrument/main/tracker_storage.c" \
  "$tracker_root/firmware/airspace-instrument/tests/tracker_policy_test.c" \
  "$tracker_test_dir/cJSON.o" -lm -o "$tracker_test_dir/tracker_test"
"$tracker_test_dir/tracker_test"
# Test exact on-demand service adapter bodies; no ESP32 or real queue involved.
receipt_main="$tracker_root/firmware/airspace-instrument/main"
sed -n '/^static int tracked_flight_slot_clamped(/,/^}/p' "$receipt_main/remote.c" > "$tracker_test_dir/receipt_slot.inc"
sed -n '/^static int route_slot_from_request(/,/^}/p' "$receipt_main/remote.c" > "$tracker_test_dir/receipt_http_slot.inc"
sed -n '/^static void route_asset_path(/,/^}/p' "$receipt_main/remote.c" > "$tracker_test_dir/receipt_path.inc"
sed -n '/^bool app_remote_committed_slot_masks(/,/^}/p' "$receipt_main/remote.c" > "$tracker_test_dir/receipt_masks.inc"
sed -n '/^cJSON \*app_tracker_snapshot(/,/^}/p' "$receipt_main/tracker.c" > "$tracker_test_dir/receipt_snapshot.inc"
sed -n '/^static void usb_cancel_own_package(/,/^}/p' "$receipt_main/remote.c" > "$tracker_test_dir/receipt_cancel.inc"
sed -n '/^    if (file_hash_matches(final_path, expected_size, expected_hash)) {/,/^    }/p' "$receipt_main/remote.c" > "$tracker_test_dir/receipt_cached_branch.inc"
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$receipt_main" -I"$tracker_json" -I"$tracker_test_dir" \
  "$tracker_root/firmware/airspace-instrument/tests/tracker_receipt_test.c" \
  "$tracker_test_dir/cJSON.o" -o "$tracker_test_dir/receipt_test"
(cd "$tracker_test_dir" && ./receipt_test)
sed -n '/^static bool save(/,/^}/p' "$receipt_main/tracker.c" > "$tracker_test_dir/queue_save.inc"
sed -n '/^static bool load(/,/^}/p' "$receipt_main/tracker.c" > "$tracker_test_dir/queue_read.inc"
sed -n '/^void app_tracker_load(/,/^}/p' "$receipt_main/tracker.c" > "$tracker_test_dir/queue_load.inc"
sed -n '/^bool app_tracker_install(/,/^}/p' "$receipt_main/tracker.c" > "$tracker_test_dir/queue_install.inc"
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$receipt_main" -I"$tracker_json" -I"$tracker_test_dir" \
  "$tracker_root/firmware/airspace-instrument/tests/tracker_install_test.c" \
  "$receipt_main/tracker_policy.c" "$receipt_main/tracker_storage.c" \
  "$tracker_test_dir/cJSON.o" -lm -o "$tracker_test_dir/install_test"
(cd "$tracker_test_dir" && ./install_test)
