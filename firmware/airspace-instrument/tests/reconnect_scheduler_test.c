// AirESP32ace
// Created by VM, December 2026

#include <assert.h>
#include <stdio.h>
#include <strings.h>
#include <time.h>
#include "network.h"
#include "data.h"

typedef uint32_t TickType_t;
typedef struct { bool opensky_enabled; char location_key[8]; } app_config_t;
static bool data_paused, api_validation_requested, aircraft_refresh_requested, full_refresh_requested;
static int opensky_rate_limited_until_unix;
static unsigned ms, return_ms, end_ms, received, requests, weather, other, failed;
static int failure_code;
static bool flap, sleep_test, persistent, disabled;
static app_data_status_t snapshot;
static unsigned sky_delay;
static int64_t esp_timer_get_time(void) { return (int64_t)ms * 1000; }
static void app_config_get(app_config_t *c) { *c = (app_config_t){.opensky_enabled = !disabled}; }
static app_data_status_t read_status(void) { return snapshot; }
static void write_status(const app_data_status_t *s) { snapshot = *s; }
void app_network_get_status(app_network_status_t *n)
{
    *n = (app_network_status_t) {
        .time_synced = true, .wifi_connected = true,
        .connection_epoch = ms < return_ms ? 1 : (flap ? 2 + ms / 5000 : 2)
    };
}

static bool fetch_weather_current(app_data_status_t *s, const app_config_t *c, bool *missed)
{
    (void)s; (void)c;
    ++weather;
    *missed = !failure_code && (persistent || ms < return_ms);
    return !*missed && failure_code == 0;
}

#define xTaskGetTickCount() ms
#define pdMS_TO_TICKS(t) (t)
#define app_launches_tick(...) ((void)0)
#define app_tracker_tick(...) ((void)0)
#define validate_api_credentials() ((void)0)
#define refresh_requested_aircraft_metadata() ((void)0)
#define refresh_requested_airline_logo() ((void)0)
#define refresh_requested_weather_radar() ((void)0)
#define refresh_aircraft_metadata_background() ((void)0)
#define set_state(...) ((void)0)
#define resolve_api_credentials_offline() ((void)0)
#define weather_config(c) app_config_get(c)
#define fetch_weather_air_quality(...) (++other, true)
#define fetch_metar(...) (++other, true)
#define fetch_iss_track(...) (++other, true)
#define aircraft_refresh_delay_ms() sky_delay
#define ulTaskNotifyTake(flag, wait) do { \
    if (ms >= end_ms) return; \
    ms += (wait); \
    data_paused = sleep_test && ms < return_ms && ms + 5000 >= return_ms; \
} while (0)

static bool fetch_aircraft(app_data_status_t *s, const app_config_t *c, bool *missed);
#include "scheduler_under_test.inc"

static bool fetch_aircraft(app_data_status_t *s, const app_config_t *c, bool *missed)
{
    assert(c->opensky_enabled && !data_paused);
    ++requests;
    ms += 2000;
    if (persistent || (ms < return_ms && (!sleep_test || requests > 1))) {
        ++failed;
        s->aircraft_http_status = failure_code;
        *missed = !failure_code && time(NULL) >= opensky_rate_limited_until_unix;
        sky_delay = AIRCRAFT_FALLBACK_REFRESH_MS;
        return failure_code == 200; /* successful empty area */
    }
    if (!received && ms >= return_ms) received = ms;
    s->aircraft_http_status = 200;
    sky_delay = AIRCRAFT_REFRESH_MS;
    return true;
}

static void run(unsigned rejoin, unsigned stop)
{
    ms = received = requests = weather = other = failed = 0;
    data_paused = false;
    return_ms = rejoin;
    end_ms = stop;
    snapshot = (app_data_status_t){0};
    data_task(NULL);
}

int main(void)
{
    unsigned worst = 0;
    sleep_test = true;
    for (unsigned t = 500000; t < 680000; t += 1000) {
        run(t, t + 10000);
        assert(failed && received >= t && received - t <= 7000);
        if (received - t > worst) worst = received - t;
    }
    printf("PASS: 180 simulated wakes, worst successful Radar latency %u ms (2 s provider)\n", worst);
    sleep_test = false;
    run(30000, 45000);
    assert(received && received <= 37000 && requests == 2 && weather == 2 && other == 3);
    const int codes[] = {200, 401, 429, 503, APP_OPENSKY_DEFERRED};
    for (unsigned i = 0; i < sizeof codes / sizeof *codes; ++i) {
        failure_code = codes[i];
        run(30000, 60000);
        assert(requests == 1 && weather == 1 && !received);
    }
    failure_code = 0;
    opensky_rate_limited_until_unix = (int)time(NULL) + 3600;
    run(30000, 60000);
    assert(requests == 1 && weather == 2);
    opensky_rate_limited_until_unix = 0;
    disabled = true;
    run(30000, 60000);
    assert(!requests && weather == 2);
    disabled = false;
    persistent = true;
    run(145000, 190000);
    assert(requests == 3); /* failed early retry didn't displace normal deadline */
    flap = true;
    run(30000, 80000);
    assert(requests == 2 && weather == 2 && other == 3);
    puts("PASS: missed feeds only, no replay of HTTP errors/empty results, cooldown, disabled Radar and flapping");
    return 0;
}
