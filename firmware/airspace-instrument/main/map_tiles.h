#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* LVGL consumes one aligned image per strip. Keeping the strips independent
 * avoids requiring a half-megabyte contiguous allocation after scene changes. */
#define MAP_TILE_PIXELS 466
#define MAP_TILE_HEIGHT 64
#define MAP_TILE_COUNT ((MAP_TILE_PIXELS + MAP_TILE_HEIGHT - 1) / MAP_TILE_HEIGHT)
#define MAP_TILE_STRIDE_BYTES 1024

typedef struct {
    uint8_t *tile[MAP_TILE_COUNT];
} map_tiles_t;

static inline unsigned map_tile_rows(unsigned i)
{
    unsigned left = MAP_TILE_PIXELS - i * MAP_TILE_HEIGHT;
    return left < MAP_TILE_HEIGHT ? left : MAP_TILE_HEIGHT;
}

static inline void map_tiles_release(map_tiles_t *tiles, void (*release)(void *))
{
    for (unsigned i = 0; i < MAP_TILE_COUNT; ++i) {
        if (tiles->tile[i]) release(tiles->tile[i]);
        tiles->tile[i] = NULL;
    }
}

/* All or none, including on a short allocation. No descriptors point into
 * a partial set; the next render may retry without leaking a single strip. */
static inline bool map_tiles_acquire(map_tiles_t *tiles, void *(*allocate)(size_t), void (*release)(void *))
{
    if (tiles->tile[0]) return true;
    for (unsigned i = 0; i < MAP_TILE_COUNT; ++i) {
        tiles->tile[i] = allocate((size_t)map_tile_rows(i) * MAP_TILE_STRIDE_BYTES);
        if (!tiles->tile[i]) {
            map_tiles_release(tiles, release);
            return false;
        }
    }
    return true;
}

static inline uint8_t *map_tiles_row(map_tiles_t *tiles, unsigned y)
{
    return tiles->tile[y / MAP_TILE_HEIGHT] + (y % MAP_TILE_HEIGHT) * MAP_TILE_STRIDE_BYTES;
}

static inline void map_tiles_copy_rgb565(map_tiles_t *tiles, const uint8_t *src)
{
    const size_t width = MAP_TILE_PIXELS * 2u;
    for (unsigned y = 0; y < MAP_TILE_PIXELS; ++y) {
        uint8_t *dst = map_tiles_row(tiles, y);
        memcpy(dst, src + y * width, width);
        memset(dst + width, 0, MAP_TILE_STRIDE_BYTES - width);
    }
}
