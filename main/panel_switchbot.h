#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PANEL_BATTERY_UNKNOWN UINT8_MAX

typedef struct {
    int tenths;
    uint8_t humidity, battery;
    int8_t rssi;
} panel_meter_t;

/* The scanner supplies addresses in NimBLE (least significant byte first) order. */
bool panel_switchbot_report(const uint8_t address[6], int8_t rssi,
                            const uint8_t *data, size_t length, uint64_t now);
void panel_switchbot_start(void);
