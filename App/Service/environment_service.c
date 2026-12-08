#include "environment_service.h"
#include "bsp_sht30.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>

#define ENVIRONMENT_STALE_MS 10000U

static environment_snapshot_t latest;

void environment_service_sample(void)
{
    bsp_sht30_sample_t sample;
    bsp_sht30_status_t result = bsp_sht30_start_measurement();
    if (result == BSP_SHT30_OK)
    {
        // 转换等待只阻塞低优先级采集任务；I2C 事务已结束、总线锁已释放。
        vTaskDelay(pdMS_TO_TICKS(BSP_SHT30_CONVERSION_MS));
        result = bsp_sht30_read_measurement(&sample);
    }

    environment_status_t status = ENVIRONMENT_READ_ERROR;
    switch (result)
    {
    case BSP_SHT30_OK: status = ENVIRONMENT_OK; break;
    case BSP_SHT30_NOT_CONNECTED: status = ENVIRONMENT_NOT_CONNECTED; break;
    case BSP_SHT30_CRC_ERROR: status = ENVIRONMENT_CRC_ERROR; break;
    default: break;
    }

    // 临界区只发布少量字段，绝不在关中断期间执行 I2C 或等待传感器。
    TickType_t now = xTaskGetTickCount();
    taskENTER_CRITICAL();
    environment_status_t previous = latest.status;
    if (result == BSP_SHT30_OK)
    {
        latest.temperature_x10 = sample.temperature_x10;
        latest.humidity_x10 = sample.humidity_x10;
        latest.sampled_tick = now;
        latest.valid = true;
    }
    latest.status = status;
    latest.version++;
    taskEXIT_CRITICAL();

    // 只在状态变化时记录，未接模块不会每两秒重复打印错误。
    if (previous != status)
        printf("[environment] SHT30 status=%u\r\n", (unsigned)status);
}

void environment_service_get_snapshot(environment_snapshot_t *snapshot)
{
    if (snapshot == NULL) return;
    taskENTER_CRITICAL();
    *snapshot = latest;
    taskEXIT_CRITICAL();

    // 短时失败保留上次读数并显示失败状态；超过十秒不再把旧值当实时数据。
    if (snapshot->valid &&
        (TickType_t)(xTaskGetTickCount() - snapshot->sampled_tick) >= pdMS_TO_TICKS(ENVIRONMENT_STALE_MS))
    {
        snapshot->valid = false;
        snapshot->status = ENVIRONMENT_STALE;
    }
}
