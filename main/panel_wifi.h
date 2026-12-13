#pragma once

#include "esp_err.h"
#include <stdbool.h>

typedef enum {
    PANEL_WIFI_DISABLED,
    PANEL_WIFI_STARTING,
    PANEL_WIFI_CONNECTING,
    PANEL_WIFI_CONNECTED,
    PANEL_WIFI_FAILED,
} panel_wifi_state_t;

bool panel_time_synchronized(void);
esp_err_t panel_wifi_start(void);
panel_wifi_state_t panel_wifi_state(void);
