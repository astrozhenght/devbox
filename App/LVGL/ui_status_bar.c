#include "ui_status_bar.h"

static lv_obj_t *background;
static bool home_wallpaper;
static bool app_active;
static void app_deleted(lv_event_t *event);

lv_coord_t ui_status_bar_get_height(lv_coord_t parent_height)
{
    return parent_height * 8 / 100;
}

static void layout_app(lv_obj_t *page)
{
    lv_obj_t *parent = lv_obj_get_parent(page);
    lv_obj_update_layout(parent);
    lv_coord_t height = lv_obj_get_content_height(parent);
    lv_coord_t top = ui_status_bar_get_height(height);
    // 用同一个边界做减法，避免 8% 与 92% 分别取整造成上下细缝。
    lv_obj_set_size(page, lv_pct(100), height - top);
    lv_obj_set_align(page, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(page, 0, top);
}

static void update_background(lv_obj_t *closing)
{
    if (background == NULL) return;
    lv_obj_t *home = lv_obj_get_parent(background);
    lv_obj_t *screen = lv_obj_get_parent(home);
    if (screen == NULL) return;
    lv_obj_t *active = NULL;
    // 只识别明确注册的 App，键盘、遮罩和下拉面板不会被误当成页面。
    for (int32_t i = (int32_t)lv_obj_get_child_cnt(screen) - 1; i >= 0; i--)
    {
        lv_obj_t *child = lv_obj_get_child(screen, i);
        if (child != closing && !lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) &&
            lv_obj_get_event_user_data(child, app_deleted) != NULL)
        {
            active = child;
            break;
        }
    }
    lv_opa_t opacity = active != NULL ? LV_OPA_COVER :
                       (home_wallpaper ? UI_HOME_TINT_OPACITY : LV_OPA_TRANSP);
    lv_color_t color = active != NULL ? lv_obj_get_style_bg_color(active, LV_PART_MAIN) :
                       lv_color_hex(UI_HOME_TINT_COLOR);
    bool changed = app_active != (active != NULL) ||
                   color.full != lv_obj_get_style_bg_color(background, LV_PART_MAIN).full ||
                   opacity != lv_obj_get_style_bg_opa(background, LV_PART_MAIN);
    app_active = active != NULL;
    if (color.full != lv_obj_get_style_bg_color(background, LV_PART_MAIN).full)
        lv_obj_set_style_bg_color(background, color, LV_PART_MAIN);
    if (lv_obj_get_style_bg_opa(background, LV_PART_MAIN) != opacity)
        lv_obj_set_style_bg_opa(background, opacity, LV_PART_MAIN);
    // 只在外观切换时通知文字层；不增加定时器或周期性重绘。
    if (changed) lv_event_send(background, LV_EVENT_VALUE_CHANGED, NULL);
}

static void app_deleted(lv_event_t *event)
{
    // DELETE 回调发生时页面尚未从父对象移除，必须显式排除它。
    update_background(lv_event_get_target(event));
}

static void screen_changed(lv_event_t *event)
{
    if (lv_event_get_target(event) == lv_event_get_current_target(event))
        update_background(NULL);
}

static void background_deleted(lv_event_t *event)
{
    if (lv_event_get_target(event) == background) background = NULL;
}

static void watch_parent(lv_obj_t *parent)
{
    if (lv_obj_get_event_user_data(parent, screen_changed) == NULL)
        lv_obj_add_event_cb(parent, screen_changed, LV_EVENT_CHILD_CHANGED, (void *)1);
}

void ui_status_bar_bind(lv_obj_t *object)
{
    background = object;
    lv_obj_add_event_cb(object, background_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *screen = lv_obj_get_parent(lv_obj_get_parent(object));
    if (screen != NULL) watch_parent(screen);
    update_background(NULL);
}

void ui_status_bar_attach_app(lv_obj_t *page)
{
    layout_app(page);
    // 非空用户数据充当注册标记，不占用页面本身的 user_data。
    if (lv_obj_get_event_user_data(page, app_deleted) == NULL)
        lv_obj_add_event_cb(page, app_deleted, LV_EVENT_DELETE, (void *)1);
    watch_parent(lv_obj_get_parent(page));
    update_background(NULL);
}

void ui_status_bar_set_home_wallpaper(bool enabled)
{
    if (home_wallpaper == enabled) return;
    home_wallpaper = enabled;
    update_background(NULL);
}

bool ui_status_bar_is_dark_home(void)
{
    return background != NULL && home_wallpaper && !app_active;
}

bool ui_status_bar_uses_light_text(void)
{
    if (background == NULL) return false;
    if (!app_active) return home_wallpaper;
    return lv_color_brightness(lv_obj_get_style_bg_color(background, LV_PART_MAIN)) < 128U;
}
