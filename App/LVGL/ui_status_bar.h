#ifndef UI_STATUS_BAR_H
#define UI_STATUS_BAR_H
#include "lvgl.h"

// 主页状态栏和时间天气卡片共用的静态半透明底色。
#define UI_HOME_TINT_COLOR   0x182536U
#define UI_HOME_TINT_OPACITY LV_OPA_40

// 仅在 LVGL 任务调用；底衬和页面的生命周期由对象删除事件自动跟踪。
lv_coord_t ui_status_bar_get_height(lv_coord_t parent_height);
void ui_status_bar_bind(lv_obj_t *background);
// 同时统一 App 根页面的布局：预留顶部状态栏，填满剩余区域。
void ui_status_bar_attach_app(lv_obj_t *page);
void ui_status_bar_set_home_wallpaper(bool enabled);
bool ui_status_bar_is_dark_home(void);
// 状态栏随深色 App 切换浅色文字，关闭 App 后重新匹配桌面背景。
bool ui_status_bar_uses_light_text(void);
#endif
