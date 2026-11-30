// AirESP32ace
// Created by VM, November 2026
#pragma once
#include <stddef.h>
#include <string.h>

/* Fixed-size queue records retain their layout. Never leave half a UTF-8
 * scalar at the end, including when reading a truncated older record. */
static inline void app_city_copy_utf8(char *out, size_t cap, const char *src)
{
    if (!cap) return;
    const unsigned char *s = (const unsigned char *)(src ? src : "");
    size_t n = 0;
    while (s[n] && n < cap - 1) {
        unsigned char ch = s[n];
        unsigned len = ch < 0x80 ? 1 : ch >= 0xc2 && ch <= 0xdf ? 2 :
                       ch >= 0xe0 && ch <= 0xef ? 3 : ch >= 0xf0 && ch <= 0xf4 ? 4 : 0;
        if (!len || len > cap - 1 - n) break;
        unsigned i = 1;
        for (; i < len && (s[n+i] & 0xc0) == 0x80; ++i) {}
        if (i != len || (ch == 0xe0 && s[n+1] < 0xa0) ||
            (ch == 0xed && s[n+1] >= 0xa0) || (ch == 0xf0 && s[n+1] < 0x90) ||
            (ch == 0xf4 && s[n+1] >= 0x90)) break;
        n += len;
    }
    memmove(out, s, n);
    out[n] = 0;
}
