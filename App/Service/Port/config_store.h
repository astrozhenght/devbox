#ifndef CONFIG_STORE_H
#define CONFIG_STORE_H
#include "config_service.h"
config_status_t config_store_load(config_values_t *values);
bool config_store_save(const config_values_t *values);
// 显式恢复默认可替换不兼容或损坏的记录；普通保存不会覆盖未知格式。
bool config_store_reset(void);
bool config_store_reset_wallpaper(const config_wallpaper_t *wallpaper);
#endif
