#include "panel_memory.h"

#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_private/freertos_idf_additions_priv.h"

static const char *TAG = "panel_memory";

static void log_heap(const char *name, uint32_t caps)
{
    multi_heap_info_t info;
    heap_caps_get_info(&info, caps | MALLOC_CAP_8BIT);
    ESP_LOGI(TAG, "%s bytes free=%zu minimum_free=%zu largest_free=%zu allocated=%zu",
             name, info.total_free_bytes, info.minimum_free_bytes,
             info.largest_free_block, info.total_allocated_bytes);
}

void panel_memory_log(void)
{
    log_heap("internal", MALLOC_CAP_INTERNAL);
    log_heap("PSRAM", MALLOC_CAP_SPIRAM);

    // Allow tasks to start between counting and taking the snapshot.
    const UBaseType_t capacity = uxTaskGetNumberOfTasks() + 4;
    typedef char task_name_t[configMAX_TASK_NAME_LEN];
    TaskStatus_t *tasks = heap_caps_malloc(capacity * (sizeof(*tasks) + sizeof(task_name_t)),
                                           MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!tasks) {
        ESP_LOGW(TAG, "Skipping stack report, insufficient PSRAM");
        return;
    }
    task_name_t *names = (task_name_t *)(tasks + capacity);

    // TaskStatus_t borrows each name from its task. Hold the same recursive
    // kernel lock as uxTaskGetSystemState until the names are copied, so a
    // task exiting on the other core cannot invalidate them during logging.
    prvTakeKernelLock();
    const UBaseType_t count = uxTaskGetSystemState(tasks, capacity, NULL);
    for (UBaseType_t i = 0; i < count; ++i) {
        memcpy(names[i], tasks[i].pcTaskName, sizeof(names[i]));
        names[i][sizeof(names[i]) - 1] = '\0';
    }
    prvReleaseKernelLock();

    if (!count) ESP_LOGW(TAG, "Skipping stack report, task list grew during sampling");
    for (UBaseType_t i = 0; i < count; ++i) {
        ESP_LOGI(TAG, "task=%s id=%u stack=%s stack_min_free=%zu bytes", names[i],
                 (unsigned)tasks[i].xTaskNumber,
                 esp_ptr_external_ram(tasks[i].pxStackBase) ? "PSRAM" : "internal",
                 tasks[i].usStackHighWaterMark * sizeof(StackType_t));
    }
    heap_caps_free(tasks);
}
