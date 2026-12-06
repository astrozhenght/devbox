#include "ui_quick_panel.h"
#include "ui_symbols.h"
#include "settings_service.h"
#include "ui_fonts.h"

typedef struct
{
    lv_obj_t *overlay;
    lv_obj_t *panel;
    lv_obj_t *brightness;
    lv_obj_t *brightness_value;
    lv_obj_t *volume;
    lv_obj_t *volume_value;
    lv_point_t close_start;
    lv_coord_t close_start_y;
    bool closing_drag;
    bool shadow_visible;
    lv_coord_t position_y;
    lv_opa_t mask_opacity;
} ui_quick_panel_context_t;

typedef enum
{
    QUICK_CONTROL_BRIGHTNESS,
    QUICK_CONTROL_VOLUME,
    QUICK_CONTROL_COUNT
} quick_control_t;

typedef struct
{
    const char *symbol;
    const char *name;
    int32_t minimum;
    lv_event_cb_t changed_cb;
} quick_control_descriptor_t;

static ui_quick_panel_context_t quick_panel;
#define QUICK_PANEL_HEIGHT 220
#define QUICK_PANEL_OPEN_Y 8

static void panel_position(void *object, int32_t y)
{
    /* 只移动面板；重复坐标不触发失效，拖动时不再刷新整屏遮罩样式。 */
    if (quick_panel.position_y == y) return;
    quick_panel.position_y = (lv_coord_t)y;
    lv_obj_set_y(object, y);
}

static void panel_mask_opacity(void *object, int32_t opacity)
{
    if (quick_panel.mask_opacity == opacity) return;
    quick_panel.mask_opacity = (lv_opa_t)opacity;
    lv_obj_set_style_bg_opa(object, (lv_opa_t)opacity, 0);
}

static void panel_hide_shadow(void)
{
    if (quick_panel.shadow_visible) {
        lv_obj_set_style_shadow_width(quick_panel.panel, 0, 0);
        quick_panel.shadow_visible = false;
    }
}

static void panel_prepare_drag(void)
{
    lv_anim_del(quick_panel.panel, panel_position);
    lv_anim_del(quick_panel.overlay, panel_mask_opacity);
    panel_hide_shadow();
    /* 手指跟随阶段只改变面板坐标，遮罩固定为 20%，避免每次位移重绘全屏。 */
    panel_mask_opacity(quick_panel.overlay, LV_OPA_20);
}

static void panel_animation_ready(lv_anim_t *animation)
{
    if (animation->end_value == -QUICK_PANEL_HEIGHT && quick_panel.overlay != NULL)
        lv_obj_del(quick_panel.overlay);
    else if (animation->end_value == QUICK_PANEL_OPEN_Y) {
        lv_obj_set_style_shadow_width(quick_panel.panel, 12, 0);
        quick_panel.shadow_visible = true;
    }
}

static void panel_animate(bool open)
{
    lv_anim_del(quick_panel.panel, panel_position);
    lv_anim_del(quick_panel.overlay, panel_mask_opacity);
    panel_hide_shadow();
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, quick_panel.panel);
    lv_anim_set_exec_cb(&animation, panel_position);
    lv_anim_set_values(&animation, quick_panel.position_y,
                       open ? QUICK_PANEL_OPEN_Y : -QUICK_PANEL_HEIGHT);
    lv_anim_set_time(&animation, 180);
    lv_anim_set_path_cb(&animation, lv_anim_path_ease_out);
    lv_anim_set_ready_cb(&animation, panel_animation_ready);
    lv_anim_start(&animation);
    /* 仅在松手吸附阶段渐变遮罩；从当前透明度起步，不随面板位置跳变。 */
    lv_anim_set_var(&animation, quick_panel.overlay);
    lv_anim_set_exec_cb(&animation, panel_mask_opacity);
    lv_anim_set_values(&animation, quick_panel.mask_opacity, open ? LV_OPA_30 : LV_OPA_TRANSP);
    lv_anim_set_ready_cb(&animation, NULL);
    lv_anim_start(&animation);
}

static void brightness_changed_cb(lv_event_t *event);
static void volume_changed_cb(lv_event_t *event);

static const quick_control_descriptor_t quick_controls[QUICK_CONTROL_COUNT] =
{
    [QUICK_CONTROL_BRIGHTNESS] = {UI_SYMBOL_BRIGHTNESS, "亮度", 5, brightness_changed_cb},
    [QUICK_CONTROL_VOLUME] = {LV_SYMBOL_BELL, "音量", 0, volume_changed_cb},
};

static void quick_panel_close(void)
{
    if (quick_panel.overlay != NULL)
    {
        panel_animate(false);
    }
}

static void overlay_event_cb(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_DELETE)
    {
        quick_panel = (ui_quick_panel_context_t){0};
    }
    else if (lv_event_get_code(event) == LV_EVENT_CLICKED &&
             lv_event_get_target(event) == quick_panel.overlay)
    {
        quick_panel_close();
    }
}

static void panel_gesture_cb(lv_event_t *event)
{
    lv_indev_t *input = lv_indev_get_act();
    if (input == NULL) return;
    lv_event_code_t code = lv_event_get_code(event);
    lv_point_t point;
    lv_indev_get_point(input, &point);
    if (code == LV_EVENT_PRESSED) {
        quick_panel.close_start = point;
        quick_panel.close_start_y = quick_panel.position_y;
        quick_panel.closing_drag = false;
    } else if (code == LV_EVENT_PRESSING) {
        lv_coord_t dy = point.y - quick_panel.close_start.y;
        lv_coord_t dx = point.x - quick_panel.close_start.x;
        if (!quick_panel.closing_drag && dy < -6 && -dy > LV_ABS(dx)) {
            quick_panel.closing_drag = true;
            panel_prepare_drag();
        }
        if (quick_panel.closing_drag)
            ui_quick_panel_drag_update(quick_panel.close_start_y + QUICK_PANEL_HEIGHT + dy);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (quick_panel.closing_drag) {
            panel_animate(quick_panel.position_y > QUICK_PANEL_OPEN_Y -
                          (QUICK_PANEL_HEIGHT + QUICK_PANEL_OPEN_Y) / 3);
        }
        quick_panel.closing_drag = false;
    }
}

static void brightness_changed_cb(lv_event_t *event)
{
    uint8_t value = (uint8_t)lv_slider_get_value(lv_event_get_target(event));
    if (settings_service_set_brightness(value))
    {
        lv_label_set_text_fmt(quick_panel.brightness_value, "%u%%", value);
    }
}

static void volume_changed_cb(lv_event_t *event)
{
    uint8_t value = (uint8_t)lv_slider_get_value(lv_event_get_target(event));
    if (settings_service_set_volume(value))
    {
        lv_label_set_text_fmt(quick_panel.volume_value, "%u%%", value);
    }
}

static void save_cb(lv_event_t *event)
{
    (void)event;
    (void)settings_service_save();
}

static lv_obj_t *quick_panel_create_slider(lv_obj_t *parent, const char *icon,
                                            const char *name,
                                            int32_t minimum,
                                            lv_obj_t **value_label)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, 60);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 16, 0);

    lv_obj_t *symbol = lv_label_create(row);
    lv_obj_set_width(symbol, 34);
    lv_obj_set_style_text_font(symbol, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_align(symbol, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(symbol, lv_color_hex(0x2196F3), 0);
    lv_label_set_text(symbol, icon);

    lv_obj_t *name_label = lv_label_create(row);
    lv_label_set_text(name_label, name);
    lv_obj_set_width(name_label, 54);
    lv_obj_set_style_text_font(name_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(name_label, lv_color_hex(0x69788B), 0);

    lv_obj_t *slider = lv_slider_create(row);
    lv_obj_set_size(slider, 0, 8);
    lv_obj_set_ext_click_area(slider, 12);
    lv_obj_set_flex_grow(slider, 1);
    lv_slider_set_range(slider, minimum, 100);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0xE1E8F0), LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0x2196F3), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0x2196F3), LV_PART_KNOB);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0x1769B0), LV_PART_KNOB | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(slider, 2, LV_PART_KNOB);
    lv_obj_set_style_border_color(slider, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_shadow_width(slider, 4, LV_PART_KNOB);
    lv_obj_set_style_shadow_opa(slider, LV_OPA_10, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 6, LV_PART_KNOB);
    lv_obj_add_event_cb(slider, save_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(slider, save_cb, LV_EVENT_PRESS_LOST, NULL);

    /* 两侧列间距加上留白块，让满量程时的滑块也与百分比保持距离。 */
    lv_obj_t *spacing = lv_obj_create(row);
    lv_obj_remove_style_all(spacing);
    lv_obj_set_size(spacing, 8, 1);
    lv_obj_clear_flag(spacing, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    *value_label = lv_label_create(row);
    lv_obj_set_width(*value_label, 78);
    /* 固定数值区宽度，避免百分比位数变化时挤动滑动条。 */
    lv_obj_set_style_text_align(*value_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_ver(*value_label, 5, 0);
    lv_obj_set_style_bg_opa(*value_label, LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_font(*value_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(*value_label, lv_color_black(), 0);
    return slider;
}

void ui_quick_panel_create(lv_obj_t *parent)
{
    settings_snapshot_t settings;
    if (quick_panel.overlay != NULL) return;
    settings_service_get_snapshot(&settings);

    quick_panel.overlay = lv_obj_create(parent);
    lv_obj_remove_style_all(quick_panel.overlay);
    lv_obj_set_size(quick_panel.overlay, lv_pct(100), lv_pct(100));
    lv_obj_add_flag(quick_panel.overlay, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(quick_panel.overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(quick_panel.overlay, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(quick_panel.overlay, overlay_event_cb, LV_EVENT_ALL, NULL);

    quick_panel.panel = lv_obj_create(quick_panel.overlay);
    lv_obj_set_size(quick_panel.panel, 560, QUICK_PANEL_HEIGHT);
    lv_obj_align(quick_panel.panel, LV_ALIGN_TOP_MID, 0, 8);
    lv_obj_set_style_bg_color(quick_panel.panel, lv_color_white(), 0);
    lv_obj_set_style_border_width(quick_panel.panel, 1, 0);
    lv_obj_set_style_border_color(quick_panel.panel, lv_color_hex(0xE4EAF1), 0);
    lv_obj_set_style_radius(quick_panel.panel, 18, 0);
    lv_obj_set_style_shadow_width(quick_panel.panel, 0, 0);
    lv_obj_set_style_shadow_opa(quick_panel.panel, LV_OPA_10, 0);
    lv_obj_set_style_pad_all(quick_panel.panel, 20, 0);
    lv_obj_set_flex_flow(quick_panel.panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(quick_panel.panel, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    /* 子控件手势传到面板后停止，确保上滑关闭回调可以收到事件。 */
    lv_obj_clear_flag(quick_panel.panel,
                      LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(quick_panel.panel, LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(quick_panel.panel, panel_gesture_cb, LV_EVENT_ALL, NULL);

    quick_panel.brightness = quick_panel_create_slider(
        quick_panel.panel, quick_controls[QUICK_CONTROL_BRIGHTNESS].symbol,
        quick_controls[QUICK_CONTROL_BRIGHTNESS].name,
        quick_controls[QUICK_CONTROL_BRIGHTNESS].minimum,
        &quick_panel.brightness_value);
    lv_slider_set_value(quick_panel.brightness, settings.brightness, LV_ANIM_OFF);
    lv_label_set_text_fmt(quick_panel.brightness_value, "%u%%", settings.brightness);
    lv_obj_add_event_cb(quick_panel.brightness,
                        quick_controls[QUICK_CONTROL_BRIGHTNESS].changed_cb,
                        LV_EVENT_VALUE_CHANGED, NULL);

    quick_panel.volume = quick_panel_create_slider(
        quick_panel.panel, quick_controls[QUICK_CONTROL_VOLUME].symbol,
        quick_controls[QUICK_CONTROL_VOLUME].name,
        quick_controls[QUICK_CONTROL_VOLUME].minimum,
        &quick_panel.volume_value);
    lv_slider_set_value(quick_panel.volume, settings.volume, LV_ANIM_OFF);
    lv_label_set_text_fmt(quick_panel.volume_value, "%u%%", settings.volume);
    lv_obj_add_event_cb(quick_panel.volume,
                        quick_controls[QUICK_CONTROL_VOLUME].changed_cb,
                        LV_EVENT_VALUE_CHANGED, NULL);
    /* 收起提示条不单独接收触摸，手势继续由面板统一处理。 */
    lv_obj_t *handle = lv_obj_create(quick_panel.panel);
    lv_obj_remove_style_all(handle);
    lv_obj_set_size(handle, 48, 4);
    lv_obj_set_style_bg_color(handle, lv_color_hex(0x69788B), 0);
    lv_obj_set_style_bg_opa(handle, LV_OPA_50, 0);
    lv_obj_set_style_radius(handle, 2, 0);
    lv_obj_clear_flag(handle, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_update_layout(quick_panel.panel);
    quick_panel.position_y = QUICK_PANEL_OPEN_Y;
    panel_position(quick_panel.panel, -QUICK_PANEL_HEIGHT);
    panel_animate(true);
}

bool ui_quick_panel_drag_begin(lv_obj_t *parent)
{
    if (quick_panel.overlay != NULL) return false;
    ui_quick_panel_create(parent);
    panel_prepare_drag();
    panel_position(quick_panel.panel, -QUICK_PANEL_HEIGHT);
    return true;
}

void ui_quick_panel_drag_update(lv_coord_t distance)
{
    lv_coord_t extent = QUICK_PANEL_HEIGHT + QUICK_PANEL_OPEN_Y;
    if (distance < 0) distance = 0;
    if (distance > extent) distance = extent;
    panel_position(quick_panel.panel, distance - QUICK_PANEL_HEIGHT);
}

void ui_quick_panel_drag_end(void)
{
    /* 松手时展开超过三分之一则吸附打开，否则以动画收回。 */
    panel_animate(quick_panel.position_y + QUICK_PANEL_HEIGHT >=
                  (QUICK_PANEL_HEIGHT + QUICK_PANEL_OPEN_Y) / 3);
}
