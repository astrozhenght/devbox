#ifndef WALLPAPER_SERVICE_H
#define WALLPAPER_SERVICE_H
#include <stdbool.h>
#include <stdint.h>

#define WALLPAPER_BUILTIN_COUNT 3U

// 1、2、5 是已移除的资源编号，不复用，以免旧配置误选另一张图片。
enum { WALLPAPER_SUMMER = 3, WALLPAPER_SPRING = 4, WALLPAPER_WINTER = 6 };
typedef enum { WALLPAPER_READY, WALLPAPER_SAVING, WALLPAPER_SAVED, WALLPAPER_SAVE_ERROR } wallpaper_status_t;
typedef struct
{
    uint16_t builtin_id;   // 0 表示默认背景；资源 ID 稳定，不随列表顺序变化。
    uint32_t version;
    wallpaper_status_t status;
} wallpaper_snapshot_t;

// 由 UI 任务调用；后台配置任务只发布配置快照，不持有控件或图片指针。
void wallpaper_service_get_snapshot(wallpaper_snapshot_t *snapshot);
bool wallpaper_service_apply(uint16_t builtin_id);
#endif
