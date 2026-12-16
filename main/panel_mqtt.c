#include "panel_mqtt.h"
#include "panel_mqtt_service.h"

#include <stdatomic.h>
#include <stdbool.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#if defined(CONFIG_HEISHA_S3_MQTT_PSRAM)
#include "esp_heap_caps.h"
#include "freertos/idf_additions.h"
#endif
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
            if (settings.broker_configured) {
                panel_mqtt_service_run();
                ESP_LOGE(TAG, "MQTT service stopped");
                break;
            }
        }
        if (state == PANEL_WIFI_FAILED) {
            ESP_LOGW(TAG, "MQTT broker unavailable: Wi-Fi failed to start");
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

#if defined(CONFIG_HEISHA_S3_MQTT_PSRAM)
    vTaskDeleteWithCaps(NULL);
#else
    vTaskDelete(NULL);
#endif
}

esp_err_t panel_mqtt_start(void)
{
    if (atomic_exchange(&started, true)) return ESP_ERR_INVALID_STATE;
    // Keep internal memory available for the OTA server during S3 startup.
#if defined(CONFIG_HEISHA_S3_MQTT_PSRAM)
    int result = xTaskCreateWithCaps(broker_task, "panel_mqtt", 8192, NULL, 3, NULL, MALLOC_CAP_SPIRAM);
#else
    int result = xTaskCreate(broker_task, "panel_mqtt", 8192, NULL, 3, NULL);
#endif
    if (result != pdPASS) {
        atomic_store(&started, false);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
