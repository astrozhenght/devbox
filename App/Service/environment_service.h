#ifndef ENVIRONMENT_SERVICE_H
#define ENVIRONMENT_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    ENVIRONMENT_WAITING = 0,
    ENVIRONMENT_OK,
    ENVIRONMENT_NOT_CONNECTED,
    ENVIRONMENT_READ_ERROR,
    ENVIRONMENT_CRC_ERROR,
    ENVIRONMENT_STALE
} environment_status_t;

typedef struct
{
    int16_t temperature_x10;
    uint16_t humidity_x10;
    uint32_t sampled_tick;       // 最近一次成功采集的系统 Tick，不受 RTC 校时影响。
    uint32_t version;            // 读数和状态一同发布，供 UI 判断是否需要刷新。
    environment_status_t status;
    bool valid;
} environment_snapshot_t;

// 仅采集任务调用；包含等待转换，禁止在 LVGL 回调或中断中调用。
void environment_service_sample(void);
// 复制完整快照，不向 UI 暴露跨任务共享的可写指针。
void environment_service_get_snapshot(environment_snapshot_t *snapshot);

#endif
