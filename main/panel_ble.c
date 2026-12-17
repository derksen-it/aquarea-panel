#include "panel_switchbot.h"
#include "panel_time.h"
#include "panel_wifi.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#if CONFIG_IDF_TARGET_ESP32P4
#include "esp_hosted_bt_host_stack.h"
#include "eh_host_mcu_transport_init_event.h"
#include "eh_common_caps.h"
#endif

static const char *TAG = "switchbot";

static int report(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    if (event->type == BLE_GAP_EVENT_DISC) {
        const struct ble_gap_disc_desc *disc = &event->disc;
        static unsigned logged, reports, responses;
        static uint64_t last_summary;
        uint64_t now = panel_now_ms();
        ++reports;
        if (disc->event_type == BLE_HCI_ADV_RPT_EVTYPE_SCAN_RSP) ++responses;
        if (now - last_summary >= 60000) {
            ESP_LOGI(TAG, "BLE reports=%u responses=%u readings=%u", reports, responses, logged);
            last_summary = now;
        }
        if (panel_switchbot_report(disc->addr.val, disc->rssi, disc->data, disc->length_data, now)) {
            ++logged;
            ESP_LOGI(TAG, "SwitchBot Meter Plus reading %u received over BLE (RSSI %d dBm)", logged, disc->rssi);
        }
    }
    return 0;
}

static void host_task(void *arg)
{
    (void)arg;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void scanner(void *arg)
{
    (void)arg;
    // Wi-Fi owns NVS, the default event loop and the P4's hosted transport.
    while (panel_wifi_state() == PANEL_WIFI_STARTING) panel_sleep_ms(200);
    if (panel_wifi_state() == PANEL_WIFI_FAILED) goto done;
#if CONFIG_IDF_TARGET_ESP32P4
    const uint8_t required = ESP_BT_SDIO_SUPPORT | ESP_BLE_ONLY_SUPPORT;
    if ((eh_host_mcu_transport_get_capabilities() & required) != required) {
        ESP_LOGW(TAG, "C6 did not report BLE over SDIO; local sensor scanning disabled");
        goto done;
    }
    esp_hosted_bt_host_stack_cfg_t bt = ESP_HOSTED_BT_HOST_STACK_CONFIG_DEFAULT();
    // Legacy C6 firmware exposes HCI at boot and ignores the BT init RPC.
    if (!eh_host_mcu_transport_get_fw_version() &&
        !eh_host_mcu_transport_peer_advertised_rpc_version()) {
        bt.bring_up_controller = false;
        ESP_LOGI(TAG, "Using legacy C6 HCI over SDIO without controller RPC");
    }
    if (esp_hosted_bt_host_stack_setup(&bt) != ESP_OK) {
        ESP_LOGW(TAG, "C6 Bluetooth controller unavailable");
        goto done;
    }
#endif
    if (nimble_port_init() != ESP_OK) {
        ESP_LOGW(TAG, "NimBLE initialization failed");
#if CONFIG_IDF_TARGET_ESP32P4
        esp_hosted_bt_host_stack_teardown();
#endif
        goto done;
    }
    nimble_port_freertos_init(host_task);
    // Keep active discovery for model identification and battery updates.
    // Units are 0.625 ms. On S3, avoid a 20 ms blind spot between windows.
    struct ble_gap_disc_params params = {.itvl = 160, .window = 128, .passive = 0, .filter_duplicates = 0};
#if CONFIG_IDF_TARGET_ESP32S3
    params.itvl = params.window;
#endif
    for (;;) {
        if (ble_hs_synced() && !ble_gap_disc_active()) {
            uint8_t type;
            int rc = ble_hs_util_ensure_addr(0);
            if (!rc) rc = ble_hs_id_infer_auto(0, &type);
            if (!rc) rc = ble_gap_disc(type, BLE_HS_FOREVER, &params, report, NULL);
            if (rc) ESP_LOGW(TAG, "BLE scan failed (%d), retrying", rc);
            else ESP_LOGI(TAG, "Scanning for SwitchBot Meter Plus");
        }
        panel_sleep_ms(3000);
    }
done:
    vTaskDelete(NULL);
}

void panel_switchbot_start(void)
{
    if (xTaskCreate(scanner, "meter_scan", 6144, NULL, 3, NULL) != pdPASS)
        ESP_LOGW(TAG, "Cannot start BLE scanner");
}
