#include "settings_service.h"
#include "bsp_lcd.h"
#include "bsp_rtc.h"
#include "music_service.h"
#include "config_service.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

#define SETTINGS_BACKUP_REGISTER  1U
#define SETTINGS_MAGIC            0xA7U
#define SETTINGS_DEFAULT_BRIGHTNESS 80U
#define SETTINGS_DEFAULT_VOLUME     50U

static settings_snapshot_t state;

void settings_service_get_weather(settings_weather_t *config)
{
    config_snapshot_t snapshot;
    config_service_get_snapshot(&snapshot);
    memset(config, 0, sizeof(*config));
    if (snapshot.values.flags & CONFIG_WEATHER)
    {
        memcpy(config->api_key, snapshot.values.api_key, sizeof(config->api_key));
        memcpy(config->location, snapshot.values.city_id, sizeof(config->location));
    }
    config->version = snapshot.weather_version;
}

bool settings_service_set_weather(const char *api_key, const char *location)
{
    // 返回 true 仅表示验证请求已提交，实际保存结果由配置服务发布。
    return config_service_request_weather(api_key, location);
}

static uint32_t settings_encode(void)
{
    return ((uint32_t)SETTINGS_MAGIC << 24) |
           ((uint32_t)state.last_audible_volume << 16) |
           ((uint32_t)state.volume << 8) |
           state.brightness;
}

void settings_service_init(void)
{
    uint32_t stored = bsp_rtc_backup_read(SETTINGS_BACKUP_REGISTER);
    uint8_t brightness = (uint8_t)stored;
    uint8_t volume = (uint8_t)(stored >> 8);
    uint8_t audible = (uint8_t)(stored >> 16);

    if ((uint8_t)(stored >> 24) != SETTINGS_MAGIC || brightness < 5U ||
        brightness > 100U || volume > 100U || audible == 0U || audible > 100U)
    {
        brightness = SETTINGS_DEFAULT_BRIGHTNESS;
        volume = SETTINGS_DEFAULT_VOLUME;
        audible = SETTINGS_DEFAULT_VOLUME;
    }
    state.brightness = brightness;
    state.volume = volume;
    state.last_audible_volume = audible;
    state.version = 1U;
    (void)bsp_lcd_set_brightness(brightness);
}

void settings_service_get_snapshot(settings_snapshot_t *snapshot)
{
    if (snapshot != NULL)
    {
        *snapshot = state;
    }
}

bool settings_service_set_brightness(uint8_t percent)
{
    if (percent < 5U || percent > 100U || !bsp_lcd_set_brightness(percent))
    {
        return false;
    }
    if (state.brightness != percent)
    {
        state.brightness = percent;
        state.version++;
    }
    return true;
}

bool settings_service_set_volume(uint8_t percent)
{
    if (percent > 100U || !music_service_command(MUSIC_VOLUME, percent))
    {
        return false;
    }
    if (percent > 0U)
    {
        state.last_audible_volume = percent;
    }
    if (state.volume != percent)
    {
        state.volume = percent;
        state.version++;
    }
    return true;
}

bool settings_service_toggle_mute(void)
{
    return settings_service_set_volume(state.volume == 0U ?
                                       state.last_audible_volume : 0U);
}

bool settings_service_save(void)
{
    return bsp_rtc_backup_write(SETTINGS_BACKUP_REGISTER, settings_encode());
}
