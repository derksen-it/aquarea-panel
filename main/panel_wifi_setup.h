#pragma once

#include <stdbool.h>
#include <stdint.h>

#define PANEL_WIFI_NETWORKS 16

typedef struct {
    char ssid[33];
    int8_t rssi;
} panel_wifi_network_t;

/* Copied to the UI without exposing any saved password. */
typedef struct {
    char ssid[33], ip[16];
    bool scanning, scan_failed, testing, failed, save_failed, unavailable;
    unsigned scan_id, count;
    panel_wifi_network_t networks[PANEL_WIFI_NETWORKS];
} panel_wifi_view_t;

void panel_wifi_snapshot(panel_wifi_view_t *view);
void panel_wifi_scan(void);
bool panel_wifi_connect(const char *ssid, const char *password);
