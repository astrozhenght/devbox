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
#include "ui_home.h"
#include "bsp_lcd.h"
#include "lv_port_disp.h"
#include <stdio.h>

#define UI_TASK_PRIORITY       3U       // 任务优先级
#define UI_TASK_STACK_DEPTH    1280U    // 堆栈大小
#define UI_TASK_PERIOD_MS      10U      // 任务周期
static TaskHandle_t ui_task_handle;     // 任务句柄

#define UI_CONFIG_LOAD_TIMEOUT_MS 2000U
#define UI_FIRST_FRAME_TIMEOUT_MS 1000U

static void ui_task_show_initial_frame(void)
{
    config_snapshot_t config;
    TickType_t started = xTaskGetTickCount();

    // 只等待本地 EEPROM，期间让出 CPU，后台配置任务和其他任务照常运行。
    // 读取失败也会发布 loaded，损坏、空配置或超时均可进入默认桌面。
    for (;;)
    {
        config_service_get_snapshot(&config);
        if (config.loaded) break;
        if ((TickType_t)(xTaskGetTickCount() - started) >= pdMS_TO_TICKS(UI_CONFIG_LOAD_TIMEOUT_MS))
        {
            printf("[ui] config load timeout, using default wallpaper\r\n");
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(UI_TASK_PERIOD_MS));
    }

    // 首次运行 LVGL 绘制前立即应用已保存壁纸，消除一秒轮询造成的白屏。
    ui_home_refresh_wallpaper();
    lv_obj_invalidate(lv_scr_act());
    uint32_t previous_frame = lv_port_disp_get_frame_count();
    started = xTaskGetTickCount();
    for (;;)
    {
        lv_task_handler();
        // 帧计数仅在 LTDC 垂直消隐换帧成功后递增，提交绘制不等于已显示。
        if (lv_port_disp_get_frame_count() != previous_frame) break;
        if ((TickType_t)(xTaskGetTickCount() - started) >= pdMS_TO_TICKS(UI_FIRST_FRAME_TIMEOUT_MS))
        {
            printf("[ui] first frame timeout\r\n");
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(UI_TASK_PERIOD_MS));
    }
    bsp_lcd_release_backlight();
}

static void ui_task_entry(void *pvParameters)
{
    (void)pvParameters;

    weather_service_init();
    ui_task_show_initial_frame();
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
