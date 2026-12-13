#pragma once

#include <stdint.h>
#ifdef ESP_PLATFORM
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static inline void panel_sleep_ms(uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms));
}

static inline uint64_t panel_now_ms(void)
{
    return (uint64_t)esp_timer_get_time() / 1000;
}
#else
#include <time.h>

static inline void panel_sleep_ms(uint32_t ms)
{
    const struct timespec delay = {.tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L};
    nanosleep(&delay, NULL);
}

static inline uint64_t panel_now_ms(void)
{
    struct timespec time;
#ifdef __ANDROID__
    /* MQTT deadlines and sensor freshness must include tablet suspend time. */
    clock_gettime(CLOCK_BOOTTIME, &time);
#else
    clock_gettime(CLOCK_MONOTONIC, &time);
#endif
    return (uint64_t)time.tv_sec * 1000 + (uint64_t)time.tv_nsec / 1000000;
}
#endif
