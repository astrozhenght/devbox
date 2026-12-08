#include "environment_task.h"
#include "environment_service.h"
#include "platform_i2c1.h"
#include "FreeRTOS.h"
#include "task.h"

static StaticTask_t environment_control;
static StackType_t environment_stack[512] __attribute__((section(".axisram")));

static void environment_task_entry(void *argument)
{
    (void)argument;
    for (;;)
    {
        // 即使未连接 SHT30，也只低频重试，不阻止桌面和其他 App 启动。
        environment_service_sample();
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

bool environment_task_create(void)
{
    // 启动调度前创建总线互斥锁，避免两个任务首次访问时重复初始化。
    if (!platform_i2c1_prepare()) return false;
    return xTaskCreateStatic(environment_task_entry, "environment", 512, NULL, 1,
                            environment_stack, &environment_control) != NULL;
}
