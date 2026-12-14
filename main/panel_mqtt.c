#include "panel_mqtt.h"
#include "panel_mqtt_service.h"

#include <stdatomic.h>
#include <stdbool.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "panel_wifi.h"
#include "panel_settings.h"

static const char *TAG = "panel_mqtt";
static atomic_bool started;

static void broker_task(void *argument)
{
    (void)argument;
    for (;;) {
        panel_wifi_state_t state = panel_wifi_state();
        if (state == PANEL_WIFI_CONNECTED) {
            panel_settings_snapshot_t settings;
            panel_settings_snapshot(&settings);
            if (settings.broker_configured) break;
        }
        if (state == PANEL_WIFI_FAILED) {
            ESP_LOGW(TAG, "MQTT broker unavailable: Wi-Fi failed to start");
            vTaskDelete(NULL);
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    panel_mqtt_service_run();
    ESP_LOGE(TAG, "MQTT service stopped");
    vTaskDelete(NULL);
}

esp_err_t panel_mqtt_start(void)
{
    if (atomic_exchange(&started, true)) return ESP_ERR_INVALID_STATE;
    if (xTaskCreate(broker_task, "panel_mqtt", 8192, NULL, 3, NULL) != pdPASS) {
        atomic_store(&started, false);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
