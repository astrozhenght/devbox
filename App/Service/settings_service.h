#ifndef SETTINGS_SERVICE_H
#define SETTINGS_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

#define SETTINGS_WEATHER_KEY_CAP 96U
#define SETTINGS_WEATHER_LOCATION_CAP 48U
typedef struct
{
    char api_key[SETTINGS_WEATHER_KEY_CAP];
    char location[SETTINGS_WEATHER_LOCATION_CAP];
    uint32_t version;
} settings_weather_t;

void settings_service_get_weather(settings_weather_t *config);
bool settings_service_set_weather(const char *api_key, const char *location);

typedef struct
{
    uint8_t brightness;
    uint8_t volume;
    uint8_t last_audible_volume;
    uint32_t version;
} settings_snapshot_t;

void settings_service_init(void);
void settings_service_get_snapshot(settings_snapshot_t *snapshot);
bool settings_service_set_brightness(uint8_t percent);
bool settings_service_set_volume(uint8_t percent);
bool settings_service_toggle_mute(void);
bool settings_service_save(void);

#endif
