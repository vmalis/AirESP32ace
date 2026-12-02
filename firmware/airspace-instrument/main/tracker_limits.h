// AirESP32ace
// Created by VM, December 2026
#pragma once
#include <stdint.h>

/* Slot indices are stable on disk, on both transports, and in artwork paths.
 * A slot owns four bank-selection bits: globe, frame, origin & destination. */
#define APP_TRACKER_SLOTS 5
#define APP_TRACKER_ASSETS_PER_SLOT 4
#define APP_TRACKER_ALL_SLOTS ((UINT32_C(1) << APP_TRACKER_SLOTS) - 1)
#define APP_TRACKER_ALL_ASSETS (UINT32_MAX >> (32 - APP_TRACKER_SLOTS * APP_TRACKER_ASSETS_PER_SLOT))
#if APP_TRACKER_SLOTS * APP_TRACKER_ASSETS_PER_SLOT > 32
#error "Persisted artwork banks need a larger field"
#endif
