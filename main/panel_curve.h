#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* For each level -4 through +5 K store the first target (tenths of a degree)
 * reaching that level. 351 means never. Ordered boundaries represent all
 * 301 targets from 5.0 to 35.0 without rounding MQTT targets to UI steps. */
typedef struct { uint16_t first[10]; } panel_curve_table_t;
#define PANEL_CURVE_ZERO {{50,50,50,50,50,351,351,351,351,351}}
#define PANEL_CURVE_SIZE 40

static inline int panel_curve_lookup(const panel_curve_table_t *table, int target)
{
    int level = -5;
    while (level < 5 && table->first[level + 5] <= target) ++level;
    return level;
}

static inline bool panel_curve_update(panel_curve_table_t *table, int target, int offset)
{
    if (target < 50 || target > 350 || offset < -5 || offset > 5 ||
        panel_curve_lookup(table, target) == offset) return false;
    for (int i = 0; i < 10; ++i) {
        if (i - 4 <= offset && table->first[i] > target) table->first[i] = target;
        if (i - 4 > offset && table->first[i] <= target) table->first[i] = target + 1;
    }
    return true;
}

static inline void panel_curve_encode(const panel_curve_table_t *table, char out[PANEL_CURVE_SIZE])
{
    for (int i = 0; i < 10; ++i) {
        int n = table->first[i];
        out[4*i] = '0' + n / 100;
        out[4*i+1] = '0' + n / 10 % 10;
        out[4*i+2] = '0' + n % 10;
        out[4*i+3] = i == 9 ? 0 : ',';
    }
}

static inline bool panel_curve_decode(const char *text, panel_curve_table_t *out)
{
    if (strlen(text) != PANEL_CURVE_SIZE - 1) return false;
    panel_curve_table_t table;
    for (int i = 0; i < 10; ++i) {
        int n = 0;
        for (int j = 0; j < 3; ++j) {
            char c = text[4*i+j];
            if (c < '0' || c > '9') return false;
            n = n * 10 + c - '0';
        }
        if (n < 50 || n > 351 || (i && n < table.first[i-1]) ||
            (i < 9 && text[4*i+3] != ',')) return false;
        table.first[i] = n;
    }
    *out = table;
    return true;
}
