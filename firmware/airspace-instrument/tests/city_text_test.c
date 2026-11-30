// AirESP32ace
// Created by VM, November 2026
#include <assert.h>
#include <string.h>
#include "../main/city_text.h"

int main(void)
{
    char buf[28];
    app_city_copy_utf8(buf, sizeof(buf), "Düsseldorf");
    assert(strcmp(buf, "Düsseldorf") == 0);
    app_city_copy_utf8(buf, 3, "Aü");
    assert(strcmp(buf, "A") == 0);
    app_city_copy_utf8(buf, 4, "Aü");
    assert(strcmp(buf, "Aü") == 0);
    app_city_copy_utf8(buf, 5, "東京");
    assert(strcmp(buf, "東") == 0);
    strcpy(buf, "A\xe7\x94");
    app_city_copy_utf8(buf, sizeof(buf), buf);
    assert(strcmp(buf, "A") == 0);
    app_city_copy_utf8(buf, sizeof(buf), "\xed\xa0\x80");  // surrogate
    assert(!*buf);
    app_city_copy_utf8(buf, sizeof(buf), "\xc0\xa0");  // overlong
    assert(!*buf);
    app_city_copy_utf8(buf, 0, NULL);
    return 0;
}
