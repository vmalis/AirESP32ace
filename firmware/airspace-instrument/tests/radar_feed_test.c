// AirESP32ace
// Created by VM, December 2026
#include <assert.h>
#include <ctype.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "provider_policy.h"
#include "aircraft_type_registry.h"
#include "cJSON.h"

typedef struct {
    char location_lat[8], location_lon[8], opensky_client_id[4], opensky_client_secret[4];
} app_config_t;
static const app_config_t config = {.location_lat="0", .location_lon="0"};
static app_sky_budget_t sky_budget[2];
static int opensky_rate_limited_until_unix, opensky_token_expires_unix;
static char opensky_access_token[1];
static int64_t tracker_priority_until, seconds;
static bool aircraft_last_fetch_used_fallback;
static const char *payload[2];
static int codes[2];
#define time(t) ((time_t)1800000000)
#define esp_timer_get_time() (seconds * 1000000)
#define read_aircraft_radius_miles() 10.0f
#define opensky_bearer_token_if_available(cfg) NULL
#define apply_metadata_cache(a) ((void)0)
#define heap_caps_free(p) free(p)
#define heap_caps_calloc(n, size, flags) calloc(n, size)
#define ESP_LOGI(tag, fmt, source, ...) ((void)(source))
#define ESP_LOGW(...) ((void)0)
#define http_get_bearer(url, bearer, size, code) http_get(url, size, code)
static char *http_get(const char *url, size_t limit, int *code)
{
    int slot = strstr(url, "airplanes.live") != NULL;
    *code = codes[slot];
    if (!payload[slot]) return NULL;
    size_t size = strlen(payload[slot]) + 1;
    assert(size <= limit);
    char *copy = malloc(size);
    assert(copy);
    return memcpy(copy, payload[slot], size);
}
#include "feed.inc"

static void crowded(int total, int stale)
{
    static char body[81920];
    size_t n = snprintf(body, sizeof body, "{\"time\":1800000000,\"states\":[");
    for (int i=0; i<total; i++) {
        assert(n + 120 < sizeof body);
        n += snprintf(body+n, sizeof body-n,
            "%s[\"%06x\",\"UAL%d\",null,%d,1800000000,0,%.7f,1200,false,120,45]",
            i ? "," : "", i+1024, i+1, i<stale ? 1799999819 : 1799999999, (i+1)*0.12/total);
    }
    snprintf(body+n, sizeof body-n, "]}");
    payload[0] = body;
    codes[0] = 200;
    seconds += 500;
    app_data_status_t view = {0};
    bool missed = false;
    assert(fetch_aircraft(&view, &config, &missed) && !missed);
    assert(view.aircraft_raw_count == total && view.aircraft_usable_count == total - stale);
    app_expire_observations(&view, time(NULL));
    int expected = total - stale;
    assert(view.aircraft_count == (expected < APP_MAX_AIRCRAFT ? expected : APP_MAX_AIRCRAFT));
}

int main(void)
{
    for (int n=1; n<=65; n++)
        for (int stale=0; stale<n; stale++) crowded(n, stale);
    crowded(512, 16);
    const int results[] = {0, 401, 429, 503};
    payload[0] = NULL;
    for (int i=0; i<4; i++) for (int j=0; j<4; j++) {
        seconds += 500;
        codes[0] = results[i]; codes[1] = results[j];
        app_data_status_t view = {0};
        bool missed = false;
        assert(!fetch_aircraft(&view, &config, &missed));
        assert(missed == (i==0 && j==0));
    }
    codes[0] = 503;
    codes[1] = 200;
    for (int i=0; i<2; i++) {
        seconds += 500;
        char backup[160];
        snprintf(backup, sizeof backup,
            "{\"now\":%d,\"ac\":[{\"hex\":\"abc123\",\"flight\":\"UAL3\",\"lat\":0.01,\"lon\":0.01,\"gs\":210,\"seen_pos\":1}]}",
            i ? 1800000000 : 1799999819);
        payload[1] = backup;
        app_data_status_t view = {0};
        bool missed = false;
        assert(fetch_aircraft(&view, &config, &missed) && !missed);
        assert(view.aircraft_count == i);
        payload[1] = NULL;
    }
    puts("PASS: 2145 crowded-feed cases, 512 aircraft, 16 failure pairs, fresh vs stale backup");
}
