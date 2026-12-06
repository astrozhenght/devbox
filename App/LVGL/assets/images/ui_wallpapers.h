#ifndef UI_WALLPAPERS_H
#define UI_WALLPAPERS_H
#include "lvgl.h"

extern const lv_img_dsc_t ui_img_wallpaper_spring;
extern const lv_img_dsc_t ui_img_wallpaper_winter;
extern const lv_img_dsc_t ui_img_wallpaper_thumb_spring;
extern const lv_img_dsc_t ui_img_wallpaper_thumb_winter;
extern const lv_img_dsc_t ui_img_wallpaper_summer;
extern const lv_img_dsc_t ui_img_wallpaper_thumb_summer;

static inline const lv_img_dsc_t *ui_wallpaper_image(uint16_t id, bool thumbnail)
{
    if (id == 3U) return thumbnail ? &ui_img_wallpaper_thumb_summer : &ui_img_wallpaper_summer;
    if (id == 4U) return thumbnail ? &ui_img_wallpaper_thumb_spring : &ui_img_wallpaper_spring;
    if (id == 6U) return thumbnail ? &ui_img_wallpaper_thumb_winter : &ui_img_wallpaper_winter;
    return NULL;
}
#endif
