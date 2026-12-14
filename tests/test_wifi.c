#include <assert.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

typedef int esp_err_t, nvs_handle_t, esp_event_base_t, esp_netif_t, wifi_init_config_t;
typedef int EventBits_t, portMUX_TYPE;
typedef void *EventGroupHandle_t;
typedef void *esp_event_handler_instance_t;
typedef struct { void (*sync_cb)(struct timeval *); } esp_sntp_config_t;
typedef struct { struct { unsigned ip; } ip_info; } ip_event_got_ip_t;
typedef struct { unsigned char ssid[33]; int rssi, authmode; } wifi_ap_record_t;
typedef struct {
    struct {
        unsigned char ssid[32], password[64];
        struct { int authmode; } threshold;
        int sae_pwe_h2e;
    } sta;
} wifi_config_t;
enum { ESP_OK, ESP_FAIL, ESP_ERR_INVALID_STATE, ESP_ERR_NO_MEM, ESP_ERR_TIMEOUT,
       WIFI_EVENT, WIFI_EVENT_STA_START, WIFI_EVENT_STA_STOP, WIFI_EVENT_STA_DISCONNECTED,
       IP_EVENT, IP_EVENT_STA_GOT_IP, IP_EVENT_STA_LOST_IP, WIFI_AUTH_WPA2_PSK, WIFI_AUTH_WPA_WPA2_PSK,
       WIFI_AUTH_WPA3_PSK, WIFI_AUTH_WPA2_WPA3_PSK, WPA3_SAE_PWE_BOTH,
       NVS_READONLY, NVS_READWRITE };
#define BIT0 1
#define BIT1 2
#define BIT2 4
#define BIT3 8
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(p) assert(!*(p))
#define portEXIT_CRITICAL(p) assert(!*(p))
#define pdPASS 1
#define pdMS_TO_TICKS(t) (t)
#define IPSTR "192.0.2.%u"
#define IP2STR(p) *(p)
#define ESP_LOGE(tag, ...) ((void)(tag))
#define ESP_LOGW ESP_LOGE
#define ESP_LOGI ESP_LOGE
#define ESP_NETIF_SNTP_DEFAULT_CONFIG(s) {0}
#define esp_netif_sntp_init(p) ((void)(p), ESP_OK)
#define nvs_flash_init() ESP_OK
#define nvs_open(name,mode,h) (*(h)=1, ESP_OK)
#define nvs_close(h) ((void)(h))
#define nvs_commit(h) ESP_OK
#define esp_netif_init() ESP_OK
#define esp_event_loop_create_default() ESP_OK
#define esp_event_loop_delete_default() ((void)0)
#define esp_netif_create_default_wifi_sta() (&netif_stub)
#define esp_netif_destroy_default_wifi(n) ((void)(n))
#define esp_event_handler_instance_register(base,id,cb,arg,h) (*(h)=&netif_stub, ESP_OK)
#define esp_event_handler_instance_unregister(...) ((void)0)
#define WIFI_INIT_CONFIG_DEFAULT() 0
#define esp_wifi_init(p) ((void)(p), ESP_OK)
#define esp_wifi_deinit() ((void)0)
#define esp_wifi_set_storage(x) ESP_OK
#define esp_wifi_set_mode(x) ESP_OK
#define esp_wifi_set_config(iface,c) (config_stub=*(c), config_stub.sta.ssid[0] == '!' ? ESP_FAIL : ESP_OK)
#define esp_wifi_start() (wifi_event(NULL,WIFI_EVENT,WIFI_EVENT_STA_START,NULL), ESP_OK)
#define esp_wifi_stop() do_stop()
#define esp_wifi_disconnect() ((void)0)
#define esp_wifi_connect() (++attempts, ESP_OK)
#define esp_wifi_scan_start(...) ESP_OK
#define esp_wifi_clear_ap_list() ((void)0)
#define xTaskCreate(fn,...) (task=fn, pdPASS)
#define vTaskDelete(h) assert(0)
#define xEventGroupCreate() (&bits_stub)
#define vEventGroupDelete(h) ((void)0)
#define xEventGroupSetBits(h,b) (bits_stub |= (b))
#define xEventGroupClearBits(h,b) (bits_stub &= ~(b))
#define xEventGroupGetBits(h) bits_stub
#define xEventGroupWaitBits(h,b,...) (bits_stub & (b))
#define esp_timer_get_time() (ms * 1000)
static unsigned ms, attempts, writes;
static int netif_stub, bits_stub;
static wifi_config_t config_stub;
static void (*task)(void *);
static unsigned char blob[98];
static int nvs_get_blob(int h, const char *key, void *out, size_t *length)
{
    assert(h && !strcmp(key, "wifi") && *length == sizeof(blob));
    memcpy(out, blob, *length);
    return ESP_OK;
}
static int nvs_set_blob(int h, const char *key, const void *value, size_t length)
{
    assert(h && !strcmp(key, "wifi") && length == sizeof(blob));
    memcpy(blob, value, length);
    ++writes;
    return ESP_OK;
}
static int esp_wifi_scan_get_ap_records(uint16_t *count, wifi_ap_record_t *records)
{
    assert(*count >= 3);
    records[0] = (wifi_ap_record_t){"Example", -44, WIFI_AUTH_WPA2_PSK};
    records[1] = (wifi_ap_record_t){"Example", -74, WIFI_AUTH_WPA2_PSK};
    records[2] = (wifi_ap_record_t){"Open", -75, 0};
    *count = 3;
    return ESP_OK;
}
static void vTaskDelay(unsigned ticks);
static int do_stop(void);
#include "panel_wifi.c"

static int do_stop(void)
{
    wifi_event(NULL, WIFI_EVENT, WIFI_EVENT_STA_STOP, NULL);
    return ESP_OK;
}

static jmp_buf done;
static void vTaskDelay(unsigned ticks)
{
    static unsigned step;
    static ip_event_got_ip_t ip = {{5}};
    panel_wifi_view_t screen;
    panel_wifi_snapshot(&screen);
    ms += ticks;
    assert(ms < 180000);
    switch (step) {
    case 0:
        assert(panel_wifi_state() == PANEL_WIFI_SETUP && !attempts);
        assert(screen.count == 1 && screen.networks[0].rssi == -44);
        if (ms < 90000) return;
        assert(panel_wifi_connect("!Rejected", "test-only"));
        break;
    case 1:
        assert(panel_wifi_state() == PANEL_WIFI_SETUP && screen.failed && !writes);
        assert(panel_wifi_connect("Example", "test-only"));
        break;
    case 2:
        assert(screen.testing && attempts == 1 && writes == 0);
        assert(!strcmp((char *)config_stub.sta.ssid, "Example"));
        wifi_event(NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, &ip);
        break;
    case 3:
        assert(!screen.testing && writes == 1 && !strcmp(screen.ip, "192.0.2.5"));
        assert(panel_wifi_connect("Other", "mistyped"));
        break;
    case 4:
        if (screen.testing) {
            assert(!screen.ip[0] && writes == 1);
            wifi_event(NULL, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, NULL);
            return;
        }
        assert(screen.failed && !strcmp(screen.ssid, "Example") && writes == 1);
        assert(!strcmp((char *)config_stub.sta.password, "test-only"));
        wifi_event(NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, &ip);
        break;
    case 5:
        assert(panel_wifi_state() == PANEL_WIFI_CONNECTED);
        wifi_event(NULL, IP_EVENT, IP_EVENT_STA_LOST_IP, NULL);
        panel_wifi_snapshot(&screen);
        assert(!screen.ip[0] && panel_wifi_state() == PANEL_WIFI_CONNECTING);
        attempts = 0;
        break;
    case 6:
        assert(attempts == 1 && writes == 1);
        wifi_event(NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, &ip);
        break;
    case 7:
        assert(panel_wifi_state() == PANEL_WIFI_CONNECTED);
        wifi_event(NULL, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, NULL);
        attempts = 0;
        break;
    case 8:
        assert(attempts == 1 && writes == 1);
        longjmp(done, 1);
    }
    ++step;
}

int main(void)
{
    assert(!panel_wifi_connect("", "test-only"));
    assert(!panel_wifi_connect("Example", "short"));
    assert(!panel_wifi_connect("Example", "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"));
    assert(panel_wifi_start() == ESP_OK);
    panel_wifi_scan();
    if (!setjmp(done)) task(NULL);
    atomic_store(&started, false);
    memset(&saved, 0, sizeof(saved));
    assert(panel_wifi_start() == ESP_OK);
    assert(!strcmp(saved.ssid, "Example") && !strcmp(saved.password, "test-only"));
    puts("PASS: setup, scan, delayed input, DHCP, fallback, reconnect and restart");
}
