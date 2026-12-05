#include "ui_task.h"

#include "FreeRTOS.h"
#include "task.h"
#include "lvgl.h"
#include "bsp_rtc.h"
#include "wifi_service_port.h"
#include "weather_service.h"
#include "system_monitor.h"
#include "config_service.h"
#include "ui_setup.h"

#define UI_TASK_PRIORITY       3U       // 任务优先级
#define UI_TASK_STACK_DEPTH    1280U    // 堆栈大小
#define UI_TASK_PERIOD_MS      10U      // 任务周期
static TaskHandle_t ui_task_handle;     // 任务句柄

static void ui_task_entry(void *pvParameters)
{
    (void)pvParameters;

    weather_service_init();
    /* 调度器启动后建立首个基线，使主页 1 秒后即可显示有效数据。 */
    system_monitor_sample(lv_tick_get());

    for (;;)
    {
        static bool time_requested;
        wifi_service_snapshot_t wifi;
        wifi_service_get_snapshot(&wifi);
        if (wifi.connected && !time_requested && bsp_rtc_require_init())
            time_requested = wifi_service_enqueue_command(WIFI_SERVICE_CMD_GET_SNTPTIME);
        wifi_service_dispatch_messages(lv_tick_get());
        config_service_poll(lv_tick_get());
        ui_setup_poll();
        weather_service_poll(lv_tick_get());
        lv_task_handler(); // 处理与 lvgl 相关的任务
        vTaskDelay(pdMS_TO_TICKS(UI_TASK_PERIOD_MS));
    }
}

bool ui_task_create(void)
{
    return xTaskCreate(ui_task_entry,
                       "ui_task",
                       UI_TASK_STACK_DEPTH,
                       NULL,
                       UI_TASK_PRIORITY,
                       &ui_task_handle) == pdPASS;
}
