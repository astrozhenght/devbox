#include "config_task.h"
#include "config_service.h"
#include "FreeRTOS.h"
#include "task.h"

static StaticTask_t config_control;
static StackType_t config_stack[1024] __attribute__((section(".axisram")));

static void config_task_entry(void *argument)
{
    (void)argument;
    // EEPROM 的加载、ACK 等待和事务写入均在低优先级任务完成。
    config_service_worker();
}

bool config_task_create(void)
{
    // 使用静态堆栈，避免挤占原有 UI、Wi-Fi 共用的 15KiB RTOS 堆。
    return config_service_create() &&
        xTaskCreateStatic(config_task_entry, "config", 1024, NULL, 1,
                          config_stack, &config_control) != NULL;
}
