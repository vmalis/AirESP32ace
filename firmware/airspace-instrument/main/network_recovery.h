// AirESP32ace
// Created by VM, December 2026
#pragma once

#include "network.h"

/* Kept under the status lock. A lease or association is not evidence of
 * working data, and a service error isn't evidence of a broken radio. */
typedef struct {
    int64_t first_failure_ms;
    int64_t last_failure_ms;
    int64_t retry_after_ms;
    int64_t check_link_ms;
    unsigned providers;
    uint8_t failures;
    uint8_t backoff;
    bool suspect_link;
} app_network_recovery_t;

static inline void app_network_clear_failures(app_network_recovery_t *r)
{
    r->providers = 0;
    r->failures = 0;
}

static inline void app_network_observe(app_network_recovery_t *r, int64_t now,
                                       app_net_provider_t provider, app_net_result_t result)
{
    if (result == APP_NET_OK) {
        app_network_clear_failures(r);
        r->backoff = 0;
        return; /* do not shorten an active cooldown */
    }
    if (provider != APP_NET_SKY && provider != APP_NET_BACKUP && provider != APP_NET_WEATHER)
        return;
    if (result != APP_NET_DNS && result != APP_NET_TCP && result != APP_NET_TIMEOUT)
        return;
    /* The three-minute fallback interval starts at request completion;
     * leave time for two slow DNS/TCP opens in the following cycle. */
    if (!r->failures || now - r->first_failure_ms > 240000) {
        app_network_clear_failures(r);
        r->first_failure_ms = now;
    }
    r->last_failure_ms = now;
    r->providers |= 1U << provider;
    if (r->failures < UINT8_MAX) ++r->failures;
}

static inline bool app_network_stalled(const app_network_recovery_t *r, int64_t now)
{
    return now >= r->retry_after_ms && r->failures >= 3 &&
           (r->providers & (r->providers - 1)) != 0 &&
           r->last_failure_ms - r->first_failure_ms >= 20000 &&
           now - r->last_failure_ms <= 30000;
}

static inline void app_network_back_off(app_network_recovery_t *r, int64_t now)
{
    const unsigned delays[] = {120, 300, 600};
    r->retry_after_ms = now + 1000 * delays[r->backoff];
    if (r->backoff < 2) ++r->backoff;
    app_network_clear_failures(r);
}
