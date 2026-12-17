#pragma once

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

// Only for zero-initialized task data. Keep locks, ISR data and DMA buffers internal.
#ifdef CONFIG_HEISHA_S3_EXTERNAL_DATA
#include "esp_attr.h"
#define PANEL_EXTERNAL_BSS EXT_RAM_BSS_ATTR
#else
#define PANEL_EXTERNAL_BSS
#endif

#ifdef CONFIG_HEISHA_S3_EXTERNAL_STACKS
#include "esp_heap_caps.h"
#define PANEL_STACK_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#endif
