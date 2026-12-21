// AirESP32ace
// Created by VM, August 2026

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "connectivity_policy.h"
#include "network.h"
#include "network_recovery.h"

/* Supply a station that can lose its address without losing association, or
 * stay "connected" indefinitely while every provider connection fails. */
typedef int esp_event_base_t;
typedef int esp_err_t;
typedef struct { char ssid[33]; int rssi; } wifi_ap_record_t;
typedef struct { struct { unsigned addr; } ip; } esp_netif_ip_info_t;
typedef struct { bool up; esp_netif_ip_info_t info; } esp_netif_t;
typedef struct { esp_netif_t *esp_netif; esp_netif_ip_info_t ip_info; } ip_event_got_ip_t;
enum { ESP_OK, WIFI_EVENT, IP_EVENT, WIFI_EVENT_STA_DISCONNECTED, IP_EVENT_STA_GOT_IP,
       IP_EVENT_STA_LOST_IP };
#define IPSTR "%u"
#define IP2STR(p) ((p)->addr)
#define ESP_LOGI(tag, ...) ((void)(tag))
static void ESP_LOGW(const char *tag, const char *fmt, ...) { assert(tag && fmt); }
#define esp_err_to_name(x) "fixture"
typedef bool *SemaphoreHandle_t;
#define xSemaphoreTake(lock, delay) do { assert(!*(lock)); *(lock) = true; } while (0)
#define xSemaphoreGive(lock) do { assert(*(lock)); *(lock) = false; } while (0)

static bool state_locked, control_locked, associated, disconnect_error;
static esp_netif_t station;
static unsigned connects, disconnects, installs, duplicate_events;
static void wifi_event_handler(void *, esp_event_base_t, int32_t, void *);
static int64_t seconds;
static int64_t esp_timer_get_time(void) { return seconds * 1000000; }
static int esp_wifi_sta_get_ap_info(wifi_ap_record_t *ap)
{
    if (!associated) return -1;
    strcpy(ap->ssid, "fixture");
    ap->rssi = -55;
    return ESP_OK;
}
static bool esp_netif_is_netif_up(esp_netif_t *net) { return net->up; }
static int esp_netif_get_ip_info(esp_netif_t *net, esp_netif_ip_info_t *ip)
{
    *ip = net->info;
    return ESP_OK;
}
static int esp_wifi_connect(void)
{
    assert(control_locked && !state_locked);
    connects++;
    return ESP_OK;
}
static int esp_wifi_disconnect(void)
{
    assert(control_locked && !state_locked);
    disconnects++;
    if (disconnect_error) return -1;
    associated = false;
    for (unsigned i = 0; i < duplicate_events; i++)
        wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, NULL);
    return ESP_OK;
}
static int esp_wifi_stop(void) { associated = false; return ESP_OK; }
static int esp_wifi_start(void) { return ESP_OK; }
static void start_sntp_once(void);
static void connect_if_configured(void);

#include "network_under_test.inc"

static void start_sntp_once(void) { sntp_started = true; }
static void connect_if_configured(void)
{
    installs++;
    station_configured = true;
    app_wifi_retry_reset(&retry, true, 0);
}
static void run_for(int n)
{
    while (n-- > 0) {
        seconds++;
        service_connection();
        assert(!control_locked && !state_locked);
    }
}
static uint32_t obtain_lease(void)
{
    station.up = associated = true;
    station.info.ip.addr = 1;
    ip_event_got_ip_t event = {.esp_netif = &station, .ip_info = station.info};
    wifi_event_handler(NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, &event);
    assert(status.wifi_connected && app_network_epoch() != 0);
    return app_network_epoch();
}
static void report(app_net_provider_t source, app_net_result_t result)
{
    app_network_report_transport(app_network_epoch(), source, result);
}

static void check_false_positives(void)
{
    ip_event_got_ip_t empty = {0};
    wifi_event_handler(NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, &empty);
    assert(!app_network_epoch());
    const uint32_t epoch = obtain_lease();
    run_for(3600);
    assert(obtain_lease() == epoch); // duplicate lease notification
    station.up = false;
    wifi_event_handler(NULL, IP_EVENT, IP_EVENT_STA_LOST_IP, NULL);
    run_for(1);
    station.up = true;
    run_for(10);
    assert(app_network_epoch() == epoch); // one failed check during renewal
    for (int i = 0; i < 60; i++) {
        report(APP_NET_SKY, APP_NET_TCP);
        run_for(10);
    }
    report(APP_NET_WEATHER, APP_NET_OK);
    for (int i = 0; i < 20; i++) {
        report(APP_NET_SKY, APP_NET_TCP);
        run_for(12);
        report(APP_NET_BACKUP, APP_NET_DNS);
        run_for(12);
        report(APP_NET_WEATHER, APP_NET_OK); // includes HTTP errors and rate limits
        run_for(12);
    }
    for (int i = 0; i < 10; i++) {
        report(APP_NET_SKY, APP_NET_TLS);
        report(APP_NET_BACKUP, APP_NET_LOCAL);
        report(APP_NET_OTHER, APP_NET_TCP);
        run_for(12);
    }
    // A dense burst, even across distinct providers, isn't sustained failure.
    report(APP_NET_SKY, APP_NET_TCP);
    report(APP_NET_BACKUP, APP_NET_TCP);
    report(APP_NET_WEATHER, APP_NET_TIMEOUT);
    run_for(180);
    assert(!disconnects && !connects && app_network_epoch() == epoch);
}

static void check_stall(void)
{
    const uint32_t old = app_network_epoch();
    report(APP_NET_WEATHER, APP_NET_OK);
    report(APP_NET_SKY, APP_NET_TCP);
    run_for(10);
    report(APP_NET_BACKUP, APP_NET_TCP);
    assert(obtain_lease() == old); // lease refresh is not a provider success
    run_for(11);
    assert(!disconnects && app_network_epoch() == old);
    report(APP_NET_WEATHER, APP_NET_TCP);
    assert(!disconnects); // only the network task can touch the driver
    run_for(1);
    assert(disconnects == 1 && !status.wifi_connected && app_network_epoch() == 0);
    assert(status.recovery_count == 1 && !connects);
    run_for(1);
    assert(connects == 1 && !installs);
    const uint32_t current = obtain_lease();
    assert(current != old);
    report(APP_NET_SKY, APP_NET_OK);
    for (int i = 0; i < 30; i++) {
        app_network_report_transport(old, i % 2 ? APP_NET_BACKUP : APP_NET_SKY, APP_NET_TCP);
        run_for(10);
    }
    assert(app_network_epoch() == current && status.last_transport == APP_NET_OK);
    assert(disconnects == 1 && connects == 1);
}

static void check_long_outage(void)
{
    int64_t previous = 0;
    unsigned recoveries = 0;
    for (int i = 0; i < 14400; i++) {
        const unsigned before = disconnects;
        const unsigned attempts = connects;
        if (i % 10 == 0 && app_network_epoch())
            report(i % 20 ? APP_NET_SKY : APP_NET_BACKUP, APP_NET_TCP);
        run_for(1);
        if (disconnects != before) {
            assert(disconnects == before + 1);
            if (recoveries) {
                const int minimum = recoveries == 1 ? 120 : recoveries == 2 ? 300 : 600;
                assert(seconds - previous >= minimum);
            }
            previous = seconds;
            recoveries++;
        }
        if (connects != attempts) {
            assert(connects == disconnects);
            obtain_lease();
        }
    }
    assert(recoveries >= 20 && recoveries <= 26 && !installs);
    report(APP_NET_SKY, APP_NET_OK);
    unsigned before = disconnects;
    run_for(1200);
    assert(disconnects == before);
    printf("PASS: 4h simulated outage, %u bounded recoveries, no profile rewrites\n", recoveries);
}

static void check_link_loss(void)
{
    const uint32_t epoch = app_network_epoch();
    wifi_event_handler(NULL, IP_EVENT, IP_EVENT_STA_LOST_IP, NULL); // late event after renewal
    run_for(30);
    assert(app_network_epoch() == epoch);
    for (int i = 0; i < 3; i++) {
        const unsigned before = connects;
        duplicate_events = i; // missing, synchronous, then duplicate disconnect
        if (i == 0) {
            station.info.ip.addr = 0;
            wifi_event_handler(NULL, IP_EVENT, IP_EVENT_STA_LOST_IP, NULL);
        } else if (i == 1) {
            station.up = false; // no IDF event, stale cached address
        } else {
            associated = false; // silent loss of the AP
        }
        for (int j = 0; j < 12 && app_network_epoch(); j++) run_for(1);
        assert(!status.wifi_connected && app_network_epoch() == 0);
        assert(connects == before);
        run_for(1);
        if (i == 2 && connects == before) run_for(1);
        assert(connects == before + 1);
        obtain_lease();
        run_for(30);
        assert(status.wifi_connected && connects == before + 1);
    }
    duplicate_events = 0;
    unsigned before = connects;
    associated = false;
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, NULL);
    assert(!app_network_epoch());
    run_for(1);
    assert(connects == before + 1);
    run_for(59);
    assert(connects == before + 1);
    run_for(1); // no DHCP or disconnect event
    assert(connects == before + 2);
    obtain_lease();
}

static void check_missing_events(void)
{
    const unsigned attempts = connects;
    uint32_t old = app_network_epoch();
    disconnect_error = true;
    report(APP_NET_SKY, APP_NET_DNS);
    run_for(14);
    report(APP_NET_BACKUP, APP_NET_DNS);
    run_for(180 + 14);
    report(APP_NET_SKY, APP_NET_DNS);
    run_for(1);
    assert(!app_network_epoch() && associated);
    run_for(1);
    assert(app_network_epoch() && app_network_epoch() != old && connects == attempts);
    disconnect_error = false;
    /* A successful association with the lease callback lost. */
    associated = false;
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, NULL);
    run_for(1);
    associated = true;
    run_for(60);
    assert(app_network_epoch() && connects == attempts + 1);
    /* Associated but no address even at the DHCP timeout. */
    associated = false;
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, NULL);
    run_for(1);
    associated = true;
    station.info.ip.addr = 0;
    run_for(60);
    assert(!app_network_epoch() && !associated);
    run_for(2);
    assert(connects == attempts + 3);
    obtain_lease();
    run_for(600);
    report(APP_NET_SKY, APP_NET_TCP);
    report(APP_NET_BACKUP, APP_NET_TCP);
    run_for(241);
    report(APP_NET_SKY, APP_NET_TCP);
    run_for(1);
    assert(app_network_epoch()); // stale evidence cannot trigger a rejoin
    report(APP_NET_SKY, APP_NET_OK);
}

static void check_sleep(void)
{
    unsigned before = disconnects;
    for (int i = 0; i < 500; i++) {
        const uint32_t old = app_network_epoch();
        const unsigned attempts = connects;
        report(APP_NET_SKY, APP_NET_TCP);
        assert(app_network_suspend());
        wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, NULL);
        wifi_event_handler(NULL, IP_EVENT, IP_EVENT_STA_LOST_IP, NULL);
        app_network_report_transport(old, APP_NET_WEATHER, APP_NET_TCP);
        run_for(65);
        assert(!app_network_epoch() && connects == attempts);
        assert(app_network_resume());
        run_for(1);
        assert(connects == attempts + 1 && obtain_lease() != old);
        run_for(10);
    }
    assert(disconnects == before);
}

int main(void)
{
    status_mutex = &state_locked;
    control_mutex = &control_locked;
    station_netif = &station;
    station_configured = status.wifi_configured = wifi_started = true;
    strcpy(status.configured_ssid, "fixture");
    check_false_positives();
    check_stall();
    check_long_outage();
    check_link_loss();
    check_missing_events();
    check_sleep();
    puts("PASS: provider isolation, stale results, lost IP, AP loss, silent driver and 500 sleep cycles");
}
