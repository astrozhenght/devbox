#ifndef CONFIG_SERVICE_H
#define CONFIG_SERVICE_H
#include <stdbool.h>
#include <stdint.h>

#define CONFIG_WIFI 1U
#define CONFIG_WEATHER 2U
typedef struct
{
    uint8_t source;       // 0=默认背景，1=内置资源，2=SD文件（后续扩展）。
    uint8_t fit;
    uint16_t builtin_id;
    char path[128];
} config_wallpaper_t;

typedef struct
{
    uint32_t flags;
    char ssid[33];
    char password[65];
    char api_key[96];
    char city_id[48];
    config_wallpaper_t wallpaper;
} config_values_t;

typedef enum
{
    CONFIG_LOADING, CONFIG_READY, CONFIG_EMPTY, CONFIG_STORAGE_ERROR,
    CONFIG_CORRUPT, CONFIG_UNSUPPORTED, CONFIG_VALIDATING, CONFIG_SAVING,
    CONFIG_SAVED, CONFIG_VALIDATION_ERROR, CONFIG_VALIDATED
} config_status_t;

typedef struct
{
    config_values_t values;
    config_status_t status;
    uint32_t version;
    uint32_t request_id;
    uint32_t completed_id;
    uint32_t weather_version;
    uint32_t error;
    bool loaded;
    bool busy;
    char city_name[48];
    char candidate_city[48];
} config_snapshot_t;

// 快照含凭据，仅供业务层使用，禁止打印到日志或普通信息页面。
void config_service_get_snapshot(config_snapshot_t *snapshot);
bool config_values_valid(const config_values_t *values);
bool config_service_request_wifi(const char *ssid, const char *password);
bool config_service_request_weather(const char *key, const char *city_id);
bool config_service_save_unverified(void);
bool config_service_request_reset(void);
bool config_service_request_reload(void);
bool config_service_request_wallpaper(const config_wallpaper_t *wallpaper, uint32_t *request_id);
void config_service_cancel_validation(uint32_t request_id);
const char *config_service_status_text(config_status_t status);
void config_service_poll(uint32_t now_ms);

// 后台任务接口：结果只更新服务状态，不访问 LVGL 对象。
void config_service_validation_complete(uint32_t request_id, bool success,
                                        uint32_t error, const char *city_name);
bool config_service_create(void);
void config_service_worker(void);
#endif
