// AirESP32ace
// Created by VM, August 2026

#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    APP_NET_SKY, APP_NET_BACKUP, APP_NET_WEATHER, APP_NET_OTHER
} app_net_provider_t;

typedef enum {
    APP_NET_UNKNOWN, APP_NET_OK, APP_NET_DNS, APP_NET_TCP, APP_NET_TIMEOUT,
    APP_NET_TLS, APP_NET_LOCAL
} app_net_result_t;

typedef enum {
    APP_WIFI_IDLE = 0,
    APP_WIFI_NO_CREDENTIALS,
    APP_WIFI_CONNECTING,
    APP_WIFI_CONNECTED,
    APP_WIFI_FAILED,
} app_wifi_state_t;

typedef struct {
    app_wifi_state_t wifi_state;
    bool wifi_configured;
    bool wifi_connected;
    char configured_ssid[33];
    char ip[16];
    int rssi;
    uint32_t connection_epoch;
    uint32_t recovery_count;
    app_net_result_t last_transport;
    bool time_synced;
    char local_time[32];
    char location_key[16];
    char location_label[48];
    char latitude[20];
    char longitude[20];
    char timezone[64];
    bool aircraft_labels_enabled;
    bool radar_wedge_enabled;
    char accent_color[12];
} app_network_status_t;

void app_network_start(void);
void app_network_get_status(app_network_status_t *status);
/* A late provider result must never change the health of a newer connection. */
uint32_t app_network_epoch(void);
void app_network_report_transport(uint32_t epoch, app_net_provider_t provider, app_net_result_t result);
void app_network_apply_config(bool reconnect_wifi);
bool app_network_suspend(void);
bool app_network_resume(void);
const char *app_wifi_state_text(app_wifi_state_t state);
