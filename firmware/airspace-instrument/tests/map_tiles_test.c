// AirESP32ace
// Created by VM, November 2026
// Model a board that already holds the packed source but whose largest
// available display allocation is only one padded tile (64 KiB).
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "map_tiles.h"

enum { width = 466, height = 466, rgb_row = width * 2, block_limit = 65536 };
_Static_assert(MAP_TILE_COUNT == 8 && MAP_TILE_HEIGHT == 64 &&
               MAP_TILE_STRIDE_BYTES == 1024, "verify the physical display geometry");

static uint8_t source[height * rgb_row];
static uint8_t *blocks[MAP_TILE_COUNT];
static size_t sizes[MAP_TILE_COUNT];
static unsigned requests, releases, fail_request;

static void *limited_alloc(size_t size)
{
    ++requests;
    if (requests == fail_request || size > block_limit) return NULL;
    assert(size > 0);
    for (unsigned i = 0; i < MAP_TILE_COUNT; i++) {
        if (!blocks[i]) {
            blocks[i] = malloc(size);
            assert(blocks[i]);
            sizes[i] = size;
            memset(blocks[i], 0xba, size);  // padding cannot pass accidentally
            return blocks[i];
        }
    }
    assert(0 && "more than eight live allocations");
    return NULL;
}

static void limited_free(void *block)
{
    if (!block) return;
    for (unsigned i = 0; i < MAP_TILE_COUNT; i++) {
        if (block == blocks[i]) {
            free(blocks[i]);
            blocks[i] = NULL;
            sizes[i] = 0;
            releases++;
            return;
        }
    }
    assert(0 && "unowned or already freed tile");
}

static void verify_empty(const map_tiles_t *tiles)
{
    for (unsigned i = 0; i < MAP_TILE_COUNT; i++)
        assert(tiles->tile[i] == NULL && blocks[i] == NULL);
}

static void check_pixels(map_tiles_t *tiles, unsigned revision)
{
    // A different byte pattern on every row, including 63/64 and 447/448.
    for (unsigned y = 0; y < height; y++)
        for (unsigned x = 0; x < rgb_row; x++)
            source[y * rgb_row + x] = (uint8_t)(y * 17 + x * 31 + revision);
    map_tiles_copy_rgb565(tiles, source);
    for (unsigned y = 0; y < height; y++) {
        uint8_t *row = map_tiles_row(tiles, y);
        assert(row == tiles->tile[y / MAP_TILE_HEIGHT] +
                      (y % MAP_TILE_HEIGHT) * MAP_TILE_STRIDE_BYTES);
        assert(!memcmp(row, source + y * rgb_row, rgb_row));
        for (unsigned x = rgb_row; x < MAP_TILE_STRIDE_BYTES; x++) assert(row[x] == 0);
    }
}

int main(void)
{
    map_tiles_t tiles = {0};
    // This many contiguous bytes would be refused by the simulated allocator.
    assert(sizeof(source) > block_limit && height * MAP_TILE_STRIDE_BYTES > block_limit);
    for (unsigned fail = 1; fail <= MAP_TILE_COUNT; fail++) {
        requests = releases = 0;
        fail_request = fail;
        assert(!map_tiles_acquire(&tiles, limited_alloc, limited_free));
        assert(requests == fail && releases == fail - 1);
        verify_empty(&tiles);
        map_tiles_release(&tiles, limited_free);
        assert(releases == fail - 1);
    }
    for (unsigned pass = 0; pass < 2; pass++) {
        requests = releases = fail_request = 0;
        assert(map_tiles_acquire(&tiles, limited_alloc, limited_free));
        assert(requests == MAP_TILE_COUNT && releases == 0);
        for (unsigned i = 0; i < MAP_TILE_COUNT; i++) {
            unsigned expected_rows = i + 1 < MAP_TILE_COUNT ? 64 : 18;
            assert(tiles.tile[i] == blocks[i] && sizes[i] == expected_rows * MAP_TILE_STRIDE_BYTES);
        }
        // An acquired set is usable even if every new allocation would fail.
        fail_request = requests + 1;
        assert(map_tiles_acquire(&tiles, limited_alloc, limited_free));
        assert(requests == MAP_TILE_COUNT);
        check_pixels(&tiles, pass * 2);
        check_pixels(&tiles, pass * 2 + 1);
        map_tiles_release(&tiles, limited_free);
        verify_empty(&tiles);
        map_tiles_release(&tiles, limited_free);
        assert(releases == MAP_TILE_COUNT);
    }
    puts("PASS: 64 KiB limit, all 8 allocation failures, rollback/retry, tile seams, final row, padding, and reuse");
    return 0;
}
