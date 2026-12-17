#include "panel_switchbot.h"
#include "panel_heishamon.h"
#include <stdio.h>
#include <string.h>

/* A Meter Plus may split the service and manufacturer data between the
 * advertisement and scan response. Only pair adjacent reports from one MAC.
 * Called serially by the NimBLE host. */
typedef struct {
    uint8_t address[6], measurement[3], battery;
    bool service;
    uint64_t time;
} fragment_t;
static fragment_t fragments[PANEL_ROOM_SENSOR_MAX];

bool panel_switchbot_report(const uint8_t address[6], int8_t rssi,
                            const uint8_t *data, size_t length, uint64_t now)
{
    const uint8_t *service = NULL, *manufacturer = NULL;
    size_t service_length = 0;
    bool standalone = false;
    while (length) {
        size_t n = *data++;
        --length;
        if (!n) break;
        if (n > length) return false;
        if (n >= 3 && data[0] == 0x16 &&
            ((data[1] == 0x3d && data[2] == 0xfd) || (data[1] == 0 && data[2] == 0x0d))) {
            if (service || n < 6 || (data[3] != 'i' && data[3] != 'I')) return false;
            service = data + 3;
            service_length = n - 3;
        }
        if (n >= 14 && data[0] == 0xff && data[1] == 0x69 && data[2] == 0x09) {
            if (manufacturer) return false;
            manufacturer = data + 3 + 8;
            // A standalone Meter Plus advertisement carries its own MAC,
            // two status bytes and all three temperature/humidity bytes.
            standalone = n == 14;
            for (int i = 0; i < 6; ++i)
                if (data[3 + i] != address[5 - i]) standalone = false;
        }
        length -= n;
        data += n;
    }
    if (!service && !manufacturer) return false;
    fragment_t *slot = fragments;
    for (size_t i = 0; i < PANEL_ROOM_SENSOR_MAX; ++i) {
        fragment_t *entry = &fragments[i];
        if (!memcmp(entry->address, address, 6)) { slot = entry; break; }
        if (entry->time < slot->time) slot = entry;
    }
    bool paired = slot->time && now - slot->time <= 2000 && !memcmp(slot->address, address, 6);
    int battery = service ? service[2] & 127 : -1;
    const uint8_t *raw = manufacturer;
    if (paired && slot->service && !service) battery = slot->battery;
    if (!raw && service_length >= 6) raw = service + 3;
    if (!raw && paired && !slot->service) raw = slot->measurement;
    if (battery > 100) return false;
    if (!raw || battery < 0) {
        memcpy(slot->address, address, 6);
        slot->time = now;
        slot->service = service != NULL;
        if (service) slot->battery = battery;
        else memcpy(slot->measurement, manufacturer, 3);
        if (!standalone) return false;
        battery = PANEL_BATTERY_UNKNOWN;
    } else if (paired) {
        slot->time = 0;
    }
    int decimal = raw[0] & 15;
    int tenths = (raw[1] & 127) * 10 + decimal;
    if (!(raw[1] & 128)) tenths = -tenths;
    int humidity = raw[2] & 127;
    if (decimal > 9 || humidity > 100 || (!tenths && !humidity) || tenths < -500 || tenths > 600)
        return false;
    char topic[48];
    snprintf(topic, sizeof(topic), "sensors/switchbot_%02X%02X%02X%02X%02X%02X/temperature",
             address[5], address[4], address[3], address[2], address[1], address[0]);
    panel_meter_t meter = {tenths, humidity, battery, rssi};
    return panel_room_meter_receive(topic, &meter, now);
}
