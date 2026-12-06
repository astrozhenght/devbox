#include "wallpaper_service.h"
#include "config_service.h"
#include <stddef.h>

static wallpaper_snapshot_t state;
static uint32_t saving_id;
static uint32_t observed_version;
static bool initialized;
static bool runtime_override;

static bool builtin_exists(uint16_t id)
{
    return id == 0U || id == WALLPAPER_SUMMER || id == WALLPAPER_SPRING || id == WALLPAPER_WINTER;
}

void wallpaper_service_get_snapshot(wallpaper_snapshot_t *snapshot)
{
    config_snapshot_t config;
    config_service_get_snapshot(&config);
    if (config.loaded && (!initialized || config.version != observed_version))
    {
        observed_version = config.version;
        if (saving_id != 0U)
        {
            if (config.completed_id == saving_id)
            {
                state.status = config.status == CONFIG_SAVED ? WALLPAPER_SAVED : WALLPAPER_SAVE_ERROR;
                if (state.status == WALLPAPER_SAVED) runtime_override = false;
                saving_id = 0;
                state.version++;
            }
        }
        else if (!runtime_override && (config.status == CONFIG_READY || config.status == CONFIG_EMPTY || config.status == CONFIG_SAVED))
        {
            // 已移除的内置资源或暂未支持的 SD 来源只回退壁纸，不损坏网络配置。
            uint16_t id = config.values.wallpaper.source == 1U ? config.values.wallpaper.builtin_id : 0U;
            if (!builtin_exists(id)) id = 0;
            if (!initialized || state.builtin_id != id) {state.builtin_id = id; state.version++;}
        }
        initialized = true;
    }
    if (snapshot != NULL) *snapshot = state;
}

bool wallpaper_service_apply(uint16_t builtin_id)
{
    if (!builtin_exists(builtin_id) || saving_id != 0U) return false;
    config_wallpaper_t config = {0};
    config.source = builtin_id != 0U ? 1U : 0U;
    config.builtin_id = builtin_id;
    uint32_t request_id;
    if (!config_service_request_wallpaper(&config, &request_id)) return false;
    // 入队成功后立即应用；写入失败仍保留当前画面，并明确提示尚未保存。
    state.builtin_id = builtin_id;
    runtime_override = true;
    state.status = WALLPAPER_SAVING;
    state.version++;
    saving_id = request_id;
    initialized = true;
    return true;
}
