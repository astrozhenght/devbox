#include "ui_setup.h"
#include "ui_settings.h"
#include "config_service.h"
#include "ui_fonts.h"
#include "lvgl.h"

static lv_obj_t *setup;
static bool offered;

static void setup_action(lv_event_t *event)
{
    bool open = (uintptr_t)lv_event_get_user_data(event) != 0;
    lv_obj_del(setup);
    setup = NULL;
    // 稍后设置只关闭入口，不伪造已配置标记，下次启动仍提示。
    if (open) ui_settings_open_network(lv_scr_act(), false);
}

void ui_setup_poll(void)
{
    if (offered) return;
    config_snapshot_t config;
    config_service_get_snapshot(&config);
    if (!config.loaded) return;
    offered = true;
    if ((config.values.flags & CONFIG_WIFI) && config.status != CONFIG_STORAGE_ERROR &&
        config.status != CONFIG_CORRUPT && config.status != CONFIG_UNSUPPORTED) return;
    setup = lv_obj_create(lv_layer_top());
    lv_obj_set_size(setup, 650, 230);
    lv_obj_center(setup);
    lv_obj_set_style_bg_color(setup, lv_color_white(), 0);
    lv_obj_set_style_radius(setup, 12, 0);
    lv_obj_set_style_text_font(setup, &ui_font_chinese_24_4, 0);
    lv_obj_clear_flag(setup, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *title = lv_label_create(setup);
    lv_label_set_text(title, "首次设置");
    lv_obj_set_style_text_color(title, lv_color_hex(0xE91E63), 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 8, 4);
    lv_obj_t *message = lv_label_create(setup);
    lv_obj_set_width(message, 580);
    lv_label_set_text(message, config_service_status_text(config.status));
    lv_obj_align(message, LV_ALIGN_TOP_LEFT, 8, 50);
    static const char *texts[] = {"稍后设置", "开始设置"};
    for (unsigned i = 0; i < 2; i++)
    {
        lv_obj_t *button = lv_btn_create(setup);
        lv_obj_set_size(button, 150, 44);
        lv_obj_align(button, LV_ALIGN_BOTTOM_RIGHT, i ? 0 : -170, 0);
        lv_obj_add_event_cb(button, setup_action, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        lv_obj_t *label = lv_label_create(button);
        lv_label_set_text(label, texts[i]);
        lv_obj_center(label);
    }
}
