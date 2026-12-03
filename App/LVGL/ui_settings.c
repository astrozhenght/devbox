#include "ui_settings.h"
#include "settings_service.h"
#include "wifi_service_port.h"
#include "ui_fonts.h"
#include "ui_images.h"
#include "bsp_lcd.h"
#include "FreeRTOS.h"
#include "task.h"
#include "ff.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SETTINGS_COLOR_BG      0xF5F7FA
#define SETTINGS_COLOR_TEXT    0x243247
#define SETTINGS_COLOR_MUTED   0x69788B
#define SETTINGS_COLOR_BORDER  0xE4EAF1
#define SETTINGS_COLOR_BLUE    0x2196F3
#define SETTINGS_COLOR_ACCENT  0x1769B0
#define SETTINGS_COLOR_TINT    0xE6F0FF

typedef enum
{
    SETTINGS_DISPLAY,
    SETTINGS_SOUND,
    SETTINGS_WIFI,
    SETTINGS_WEATHER,
    SETTINGS_DEVICE,
    SETTINGS_VERSION,
    SETTINGS_CATEGORY_COUNT
} settings_category_t;

typedef struct
{
    const char *name;
    const char *symbol;
    void (*create)(void);
} settings_category_descriptor_t;

static void settings_create_display(void);
static void settings_create_sound(void);
static void settings_create_wifi(void);
static void settings_create_weather(void);
static void settings_create_device(void);
static void settings_create_version(void);

static const settings_category_descriptor_t categories[SETTINGS_CATEGORY_COUNT] =
{
    [SETTINGS_DISPLAY] = {"显示和亮度", LV_SYMBOL_EYE_OPEN, settings_create_display},
    [SETTINGS_SOUND] = {"声音", LV_SYMBOL_BELL, settings_create_sound},
    [SETTINGS_WIFI] = {"Wi-Fi", LV_SYMBOL_WIFI, settings_create_wifi},
    [SETTINGS_WEATHER] = {"天气", LV_SYMBOL_REFRESH, settings_create_weather},
    [SETTINGS_DEVICE] = {"设备信息", LV_SYMBOL_SETTINGS, settings_create_device},
    [SETTINGS_VERSION] = {"版本信息", LV_SYMBOL_LIST, settings_create_version},
};

typedef struct
{
    lv_obj_t *root;
    lv_obj_t *content;
    lv_obj_t *category_buttons[SETTINGS_CATEGORY_COUNT];
    lv_obj_t *brightness_slider;
    lv_obj_t *brightness_value;
    lv_obj_t *volume_slider;
    lv_obj_t *volume_value;
    lv_obj_t *mute_label;
    lv_obj_t *wifi_dialog;
    lv_obj_t *ssid_input;
    lv_obj_t *password_input;
    lv_obj_t *keyboard;
    lv_obj_t *wifi_message;
    lv_timer_t *refresh_timer;
    settings_category_t category;
    settings_snapshot_t settings;
    wifi_service_snapshot_t wifi;
    uint8_t selected_security;
    bool weather_edit;
} ui_settings_context_t;

static ui_settings_context_t ui;

static void settings_show_category(settings_category_t category);

static const lv_img_dsc_t *wifi_image(bool available, int rssi)
{
    return ui_wifi_img_get(available, rssi);
}

static lv_obj_t *wifi_icon(lv_obj_t *parent, const lv_img_dsc_t *source)
{
    lv_obj_t *image = lv_img_create(parent);
    lv_img_set_src(image, source);
    lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    return image;
}

static void settings_root_deleted(lv_event_t *event)
{
    (void)event;
    if (ui.refresh_timer != NULL)
    {
        lv_timer_del(ui.refresh_timer);
    }
    ui = (ui_settings_context_t){0};
}

static lv_obj_t *settings_label(lv_obj_t *parent, const char *text,
                                const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static lv_obj_t *settings_card(lv_obj_t *parent)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_width(card, lv_pct(100));
    lv_obj_set_style_bg_color(card, lv_color_white(), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_pad_all(card, 18, 0);
    lv_obj_set_style_pad_row(card, 16, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

static lv_obj_t *settings_value_row(lv_obj_t *parent, const char *title,
                                     lv_obj_t **value_label)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), 54);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 16, 0);
    lv_obj_t *title_label = settings_label(row, title, &ui_font_chinese_24_4,
                                           SETTINGS_COLOR_TEXT);
    lv_obj_set_width(title_label, 110);
    lv_obj_t *slider = lv_slider_create(row);
    lv_obj_set_size(slider, 0, 10);
    lv_obj_set_flex_grow(slider, 1);
    lv_obj_set_ext_click_area(slider, 12);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0xE1E8F0), LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(SETTINGS_COLOR_BLUE),
                              LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(SETTINGS_COLOR_ACCENT), LV_PART_KNOB);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0x12558F), LV_PART_KNOB | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(slider, 2, LV_PART_KNOB);
    lv_obj_set_style_border_color(slider, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_shadow_width(slider, 0, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 9, LV_PART_KNOB);
    *value_label = settings_label(row, "0%", &ui_font_chinese_24_4,
                                  SETTINGS_COLOR_ACCENT);
    lv_obj_set_width(*value_label, 78);
    lv_obj_set_style_text_align(*value_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_ver(*value_label, 5, 0);
    lv_obj_set_style_radius(*value_label, 8, 0);
    lv_obj_set_style_bg_color(*value_label, lv_color_hex(SETTINGS_COLOR_TINT), 0);
    lv_obj_set_style_bg_opa(*value_label, LV_OPA_COVER, 0);
    return slider;
}

static void settings_save_cb(lv_event_t *event)
{
    (void)event;
    (void)settings_service_save();
}

static void brightness_changed(lv_event_t *event)
{
    uint8_t value = (uint8_t)lv_slider_get_value(lv_event_get_target(event));
    if (settings_service_set_brightness(value))
        lv_label_set_text_fmt(ui.brightness_value, "%u%%", value);
}

static void volume_changed(lv_event_t *event)
{
    uint8_t value = (uint8_t)lv_slider_get_value(lv_event_get_target(event));
    if (settings_service_set_volume(value))
        lv_label_set_text_fmt(ui.volume_value, "%u%%", value);
}

static void mute_clicked(lv_event_t *event)
{
    (void)event;
    if (settings_service_toggle_mute())
    {
        settings_service_get_snapshot(&ui.settings);
        lv_slider_set_value(ui.volume_slider, ui.settings.volume, LV_ANIM_OFF);
        lv_label_set_text_fmt(ui.volume_value, "%u%%", ui.settings.volume);
        lv_label_set_text(ui.mute_label, ui.settings.volume == 0U ? "取消静音" : "静音");
        (void)settings_service_save();
    }
}

static void settings_create_display(void)
{
    lv_obj_t *card = settings_card(ui.content);
    lv_obj_set_height(card, 140);
    settings_label(card, "屏幕亮度", &ui_font_chinese_24_4, SETTINGS_COLOR_TEXT);
    ui.brightness_slider = settings_value_row(card, "亮度", &ui.brightness_value);
    lv_slider_set_range(ui.brightness_slider, 5, 100);
    lv_slider_set_value(ui.brightness_slider, ui.settings.brightness, LV_ANIM_OFF);
    lv_label_set_text_fmt(ui.brightness_value, "%u%%", ui.settings.brightness);
    lv_obj_add_event_cb(ui.brightness_slider, brightness_changed,
                        LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ui.brightness_slider, settings_save_cb,
                        LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(ui.brightness_slider, settings_save_cb,
                        LV_EVENT_PRESS_LOST, NULL);
}

static void settings_create_sound(void)
{
    lv_obj_t *card = settings_card(ui.content);
    lv_obj_set_height(card, 200);
    settings_label(card, "媒体声音", &ui_font_chinese_24_4, SETTINGS_COLOR_TEXT);
    ui.volume_slider = settings_value_row(card, "音量", &ui.volume_value);
    lv_slider_set_range(ui.volume_slider, 0, 100);
    lv_slider_set_value(ui.volume_slider, ui.settings.volume, LV_ANIM_OFF);
    lv_label_set_text_fmt(ui.volume_value, "%u%%", ui.settings.volume);
    lv_obj_add_event_cb(ui.volume_slider, volume_changed, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ui.volume_slider, settings_save_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(ui.volume_slider, settings_save_cb, LV_EVENT_PRESS_LOST, NULL);

    lv_obj_t *mute = lv_btn_create(card);
    lv_obj_set_size(mute, 116, 42);
    lv_obj_set_style_bg_color(mute, lv_color_hex(0xE6F0FF), 0);
    lv_obj_set_style_shadow_width(mute, 0, 0);
    lv_obj_set_style_radius(mute, 8, 0);
    lv_obj_set_style_text_color(mute, lv_color_hex(0x2767B2), 0);
    lv_obj_add_event_cb(mute, mute_clicked, LV_EVENT_CLICKED, NULL);
    ui.mute_label = settings_label(mute, ui.settings.volume == 0U ? "取消静音" : "静音",
                                   &ui_font_chinese_24_4, 0x2767B2);
    lv_obj_center(ui.mute_label);
}

static void wifi_input_focused(lv_event_t *event)
{
    lv_keyboard_set_textarea(ui.keyboard, lv_event_get_target(event));
}

static void wifi_dialog_deleted(lv_event_t *event)
{
    (void)event;
    ui.wifi_dialog = NULL;
    ui.ssid_input = NULL;
    ui.password_input = NULL;
    ui.keyboard = NULL;
}

static void wifi_dialog_close(lv_event_t *event)
{
    (void)event;
    if (ui.wifi_dialog != NULL) lv_obj_del(ui.wifi_dialog);
}

static void wifi_connect_clicked(lv_event_t *event)
{
    (void)event;
    const char *ssid = lv_textarea_get_text(ui.ssid_input);
    const char *password = lv_textarea_get_text(ui.password_input);
    if (ui.weather_edit)
    {
        if (!settings_service_set_weather(ssid, password))
        {
            lv_label_set_text(ui.wifi_message, "请输入有效的 API Key / 地区");
            return;
        }
        lv_obj_del(ui.wifi_dialog);
        settings_show_category(SETTINGS_WEATHER);
        return;
    }
    if (ui.selected_security != 0U && password[0] == '\0')
    {
        lv_label_set_text(ui.wifi_message, "请输入密码");
        return;
    }
    if (!wifi_service_request_connect(ssid, password))
    {
        lv_label_set_text(ui.wifi_message, "连接请求未提交");
        return;
    }
    lv_obj_del(ui.wifi_dialog);
}

static void wifi_open_dialog(const char *ssid, uint8_t security, bool weather_edit)
{
    ui.weather_edit = weather_edit;
    ui.selected_security = security;
    ui.wifi_dialog = lv_obj_create(ui.root);
    lv_obj_set_size(ui.wifi_dialog, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(ui.wifi_dialog, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(ui.wifi_dialog, LV_OPA_40, 0);
    lv_obj_set_style_border_width(ui.wifi_dialog, 0, 0);
    lv_obj_set_style_radius(ui.wifi_dialog, 0, 0);
    lv_obj_add_flag(ui.wifi_dialog, LV_OBJ_FLAG_FLOATING);
    lv_obj_add_event_cb(ui.wifi_dialog, wifi_dialog_deleted, LV_EVENT_DELETE, NULL);

    lv_obj_t *box = lv_obj_create(ui.wifi_dialog);
    lv_obj_set_size(box, 640, 430);
    lv_obj_center(box);
    lv_obj_set_style_bg_color(box, lv_color_white(), 0);
    lv_obj_set_style_radius(box, 12, 0);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_border_color(box, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
    lv_obj_set_style_shadow_width(box, 18, 0);
    lv_obj_set_style_shadow_opa(box, LV_OPA_10, 0);
    lv_obj_set_style_pad_all(box, 14, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    /* 表单间距在键盘定位后计算，确保网络、密码、键盘之间留白相同。 */
    lv_obj_t *title_symbol = settings_label(box, LV_SYMBOL_WIFI,
                                            &ui_font_chinese_24_4, SETTINGS_COLOR_BLUE);
    lv_obj_align(title_symbol, LV_ALIGN_TOP_LEFT, 0, 5);
    lv_obj_t *title = settings_label(box, weather_edit ? "天气设置" : "连接 Wi-Fi", &ui_font_chinese_24_4,
                                     SETTINGS_COLOR_TEXT);
    lv_obj_align_to(title, title_symbol, LV_ALIGN_OUT_RIGHT_MID, 10, 0);

    lv_obj_t *ssid_label = settings_label(box, weather_edit ? "Key" : "网络", &ui_font_chinese_24_4,
                                          SETTINGS_COLOR_MUTED);
    ui.ssid_input = lv_textarea_create(box);
    lv_obj_set_size(ui.ssid_input, 396, 42);
    lv_obj_align(ui.ssid_input, LV_ALIGN_TOP_LEFT, 70, 48);
    lv_textarea_set_one_line(ui.ssid_input, true);
    lv_textarea_set_max_length(ui.ssid_input, weather_edit ? SETTINGS_WEATHER_KEY_CAP - 1U : WIFI_SERVICE_SSID_CAP - 1U);
    lv_textarea_set_password_mode(ui.ssid_input, weather_edit);
    lv_textarea_set_text(ui.ssid_input, ssid);
    lv_obj_set_style_text_font(ui.ssid_input, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_border_color(ui.ssid_input, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
    lv_obj_set_style_border_color(ui.ssid_input, lv_color_hex(SETTINGS_COLOR_BLUE),
                                  LV_STATE_FOCUSED);
    lv_obj_set_style_radius(ui.ssid_input, 8, 0);

    lv_obj_t *password_label = settings_label(box, weather_edit ? "地区" : "密码", &ui_font_chinese_24_4,
                                              SETTINGS_COLOR_MUTED);
    ui.password_input = lv_textarea_create(box);
    lv_obj_set_size(ui.password_input, 396, 42);
    lv_textarea_set_one_line(ui.password_input, true);
    lv_textarea_set_password_mode(ui.password_input, !weather_edit);
    lv_textarea_set_max_length(ui.password_input, weather_edit ? SETTINGS_WEATHER_LOCATION_CAP - 1U : WIFI_SERVICE_PASSWORD_CAP - 1U);
    lv_textarea_set_placeholder_text(ui.password_input,
        security == 0U ? "开放网络，无需密码" : "Wi-Fi 密码");
    lv_obj_set_style_text_font(ui.password_input, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_border_color(ui.password_input, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
    lv_obj_set_style_border_color(ui.password_input, lv_color_hex(SETTINGS_COLOR_BLUE),
                                  LV_STATE_FOCUSED);
    lv_obj_set_style_radius(ui.password_input, 8, 0);
    if (weather_edit)
    {
        settings_weather_t config;
        settings_service_get_weather(&config);
        lv_textarea_set_text(ui.password_input, config.location);
    }

    lv_obj_t *connect = lv_btn_create(box);
    lv_obj_set_size(connect, 126, 42);
    lv_obj_align(connect, LV_ALIGN_TOP_RIGHT, 0, 48);
    lv_obj_set_style_bg_color(connect, lv_color_hex(SETTINGS_COLOR_BLUE), 0);
    lv_obj_set_style_bg_color(connect, lv_color_hex(SETTINGS_COLOR_ACCENT),
                              LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(connect, 0, 0);
    lv_obj_set_style_radius(connect, 8, 0);
    settings_label(connect, weather_edit ? "应用" : "连接", &ui_font_chinese_24_4, 0xFFFFFF);
    lv_obj_center(lv_obj_get_child(connect, 0));
    lv_obj_add_event_cb(connect, wifi_connect_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cancel = lv_btn_create(box);
    lv_obj_set_size(cancel, 126, 42);
    lv_obj_set_style_bg_color(cancel, lv_color_white(), 0);
    lv_obj_set_style_bg_color(cancel, lv_color_hex(0xEAF0F7), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(cancel, 1, 0);
    lv_obj_set_style_border_color(cancel, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
    lv_obj_set_style_shadow_width(cancel, 0, 0);
    lv_obj_set_style_radius(cancel, 8, 0);
    settings_label(cancel, "取消", &ui_font_chinese_24_4, SETTINGS_COLOR_TEXT);
    lv_obj_center(lv_obj_get_child(cancel, 0));
    lv_obj_add_event_cb(cancel, wifi_dialog_close, LV_EVENT_CLICKED, NULL);

    ui.wifi_message = settings_label(box, "", &ui_font_chinese_24_4, 0xD14343);
    lv_obj_set_width(ui.wifi_message, 350);
    lv_obj_set_style_text_align(ui.wifi_message, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(ui.wifi_message, LV_ALIGN_TOP_RIGHT, 0, 5);

    ui.keyboard = lv_keyboard_create(box);
    lv_obj_set_size(ui.keyboard, lv_pct(100), 194);
    lv_obj_align(ui.keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_radius(ui.keyboard, 8, 0);
    lv_obj_set_style_border_width(ui.keyboard, 1, 0);
    lv_obj_set_style_border_color(ui.keyboard, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
    lv_obj_set_style_text_font(ui.keyboard, &ui_font_chinese_24_4, 0);
    lv_keyboard_set_popovers(ui.keyboard, true);

    /* 两个输入框等高：密码行起点取网络行与键盘起点的中点，上下净间距即相等。 */
    lv_obj_update_layout(box);
    lv_coord_t password_y = (lv_obj_get_y(ui.ssid_input) + lv_obj_get_y(ui.keyboard)) / 2;
    lv_obj_align(ui.password_input, LV_ALIGN_TOP_LEFT, 70, password_y);
    lv_obj_align_to(ssid_label, ui.ssid_input, LV_ALIGN_OUT_LEFT_MID, -22, 0);
    lv_obj_align_to(password_label, ui.password_input, LV_ALIGN_OUT_LEFT_MID, -22, 0);
    lv_obj_align(cancel, LV_ALIGN_TOP_RIGHT, 0, password_y);
    lv_obj_add_event_cb(ui.ssid_input, wifi_input_focused, LV_EVENT_FOCUSED, NULL);
    lv_obj_add_event_cb(ui.password_input, wifi_input_focused, LV_EVENT_FOCUSED, NULL);
    lv_keyboard_set_textarea(ui.keyboard, security == 0U ? ui.ssid_input : ui.password_input);
}

static void wifi_network_clicked(lv_event_t *event)
{
    const wifi_service_network_t *network = lv_event_get_user_data(event);
    wifi_open_dialog(network->ssid, network->security, false);
}

static void weather_edit_clicked(lv_event_t *event)
{
    (void)event;
    settings_weather_t config;
    settings_service_get_weather(&config);
    wifi_open_dialog(config.api_key, 0, true);
}

static void settings_create_weather(void)
{
    settings_weather_t config;
    settings_service_get_weather(&config);
    lv_obj_t *card = settings_card(ui.content);
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    settings_label(card, "心知天气", &ui_font_chinese_24_4, SETTINGS_COLOR_TEXT);
    settings_label(card, "API_KEY: ********", &ui_font_chinese_24_4, SETTINGS_COLOR_MUTED);
    lv_obj_t *location = settings_label(card, "", &ui_font_chinese_24_4, SETTINGS_COLOR_TEXT);
    lv_label_set_text_fmt(location, "地区: %s", config.location);
    lv_obj_set_width(location, lv_pct(100));
    lv_label_set_long_mode(location, LV_LABEL_LONG_DOT);
    settings_label(card, "地区使用拼音或城市 ID", &ui_font_chinese_24_4, SETTINGS_COLOR_MUTED);
    settings_label(card, "重启后恢复默认设置", &ui_font_chinese_24_4, SETTINGS_COLOR_MUTED);
    lv_obj_t *edit = lv_btn_create(card);
    lv_obj_set_size(edit, 140, 42);
    lv_obj_set_style_bg_color(edit, lv_color_hex(SETTINGS_COLOR_BLUE), 0);
    lv_obj_set_style_shadow_width(edit, 0, 0);
    lv_obj_t *label = settings_label(edit, "修改", &ui_font_chinese_24_4, 0xFFFFFF);
    lv_obj_center(label);
    lv_obj_add_event_cb(edit, weather_edit_clicked, LV_EVENT_CLICKED, NULL);
}

static void wifi_scan_clicked(lv_event_t *event)
{
    (void)event;
    if (!wifi_service_request_scan()) settings_show_category(SETTINGS_WIFI);
}

static void wifi_disconnect_clicked(lv_event_t *event)
{
    (void)event;
    if (!wifi_service_request_disconnect()) settings_show_category(SETTINGS_WIFI);
}

static lv_obj_t *wifi_action_button(lv_obj_t *parent, const char *text,
                                    lv_event_cb_t callback)
{
    lv_obj_t *button = lv_btn_create(parent);
    lv_obj_set_size(button, 80, 38);
    lv_obj_set_style_bg_color(button, lv_color_white(), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xEAF0F7), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_radius(button, 6, 0);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_text_color(button, lv_color_hex(SETTINGS_COLOR_TEXT), 0);
    lv_obj_set_style_text_color(button, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(button,
        lv_palette_main(callback == wifi_disconnect_clicked ? LV_PALETTE_RED : LV_PALETTE_GREEN),
        LV_STATE_PRESSED);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &ui_font_chinese_24_4, 0);
    lv_obj_center(label);
    return button;
}

static void settings_create_wifi(void)
{
    lv_obj_t *header = settings_card(ui.content);
    lv_obj_set_height(header, 56);
    lv_obj_set_style_pad_hor(header, 12, 0);
    lv_obj_set_style_pad_ver(header, 0, 0);
    lv_obj_set_style_pad_column(header, 8, 0);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    settings_label(header, LV_SYMBOL_WIFI, &ui_font_chinese_24_4, SETTINGS_COLOR_BLUE);
    bool failed = ui.wifi.version > 0U && ui.wifi.status != WIFI_SERVICE_STATUS_OK;
    lv_obj_t *status = settings_label(header,
        ui.wifi.busy ? "正在处理…" :
        ui.wifi.connected ? "已连接" :
        failed ? "操作失败" : "未连接",
        &ui_font_chinese_24_4,
        ui.wifi.busy ? SETTINGS_COLOR_ACCENT : ui.wifi.connected ? 0x27864A :
        failed ? 0xD94757 : SETTINGS_COLOR_MUTED);
    lv_obj_set_style_pad_hor(status, 8, 0);
    lv_obj_set_style_pad_ver(status, 3, 0);
    lv_obj_set_style_radius(status, 8, 0);
    lv_obj_set_style_bg_color(status,
        lv_color_hex(ui.wifi.connected && !ui.wifi.busy ? 0xEAF6EE : 0xF0F4F8), 0);
    lv_obj_set_style_bg_opa(status, LV_OPA_COVER, 0);

    lv_obj_t *ssid = settings_label(header, ui.wifi.connected ? ui.wifi.ssid : "",
                                    &ui_font_chinese_24_4, SETTINGS_COLOR_TEXT);
    lv_obj_set_width(ssid, 0);
    lv_obj_set_flex_grow(ssid, 1);
    lv_label_set_long_mode(ssid, LV_LABEL_LONG_DOT);
    wifi_action_button(header, "扫描", wifi_scan_clicked);
    if (ui.wifi.connected)
        wifi_action_button(header, "断开", wifi_disconnect_clicked);

    lv_obj_t *list = settings_card(ui.content);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_style_pad_hor(list, 12, 0);
    lv_obj_set_style_pad_ver(list, 8, 0);
    lv_obj_set_style_pad_row(list, 4, 0);
    lv_obj_t *heading = lv_obj_create(list);
    lv_obj_remove_style_all(heading);
    lv_obj_set_size(heading, lv_pct(100), 32);
    lv_obj_set_flex_flow(heading, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(heading, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    settings_label(heading, "可用网络", &ui_font_chinese_24_4, SETTINGS_COLOR_TEXT);
    lv_obj_t *count = settings_label(heading, "", &ui_font_chinese_24_4,
                                     SETTINGS_COLOR_MUTED);
    lv_label_set_text_fmt(count, "共 %u 个", (unsigned)ui.wifi.scan.count);

    /* 表头保持可见，只有网络行占用并滚动剩余空间。 */
    lv_obj_t *networks = lv_obj_create(list);
    lv_obj_remove_style_all(networks);
    lv_obj_set_width(networks, lv_pct(100));
    lv_obj_set_flex_grow(networks, 1);
    lv_obj_set_flex_flow(networks, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(networks, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(networks, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_row(networks, 2, 0);
    if (ui.wifi.scan.count == 0U)
    {
        settings_label(networks, "点击扫描查找附近的 Wi-Fi", &ui_font_chinese_24_4,
                       SETTINGS_COLOR_MUTED);
    }
    for (uint8_t i = 0; i < ui.wifi.scan.count; i++)
    {
        wifi_service_network_t *network = &ui.wifi.scan.networks[i];
        lv_obj_t *row = lv_btn_create(networks);
        lv_obj_set_size(row, lv_pct(100), 41);
        lv_obj_set_style_pad_hor(row, 8, 0);
        lv_obj_set_style_pad_ver(row, 0, 0);
        lv_obj_set_style_pad_column(row, 10, 0);
        lv_obj_set_style_bg_color(row, lv_color_white(), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(SETTINGS_COLOR_TINT), LV_STATE_PRESSED);
        lv_obj_set_style_shadow_width(row, 0, 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
        lv_obj_set_style_radius(row, 8, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_add_event_cb(row, wifi_network_clicked, LV_EVENT_CLICKED, network);

        wifi_icon(row, wifi_image(true, network->rssi));
        lv_obj_t *name = settings_label(row, network->ssid, &ui_font_chinese_24_4,
                                        SETTINGS_COLOR_TEXT);
        lv_obj_set_width(name, 0);
        lv_obj_set_flex_grow(name, 1);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_t *signal = settings_label(row, "", &ui_font_chinese_24_4,
                                          SETTINGS_COLOR_MUTED);
        lv_label_set_text_fmt(signal, "%d dBm", (int)network->rssi);
        lv_obj_set_width(signal, 96);
        lv_obj_set_style_text_align(signal, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_t *security_label = settings_label(row,
            network->security == 0U ? "开放" : "加密",
            &ui_font_chinese_24_4,
            network->security == 0U ? 0x27864A : SETTINGS_COLOR_BLUE);
        lv_obj_set_width(security_label, 66);
        lv_obj_set_style_text_align(security_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_ver(security_label, 3, 0);
        lv_obj_set_style_radius(security_label, 7, 0);
        lv_obj_set_style_bg_color(security_label,
            lv_color_hex(network->security == 0U ? 0xEAF6EE : SETTINGS_COLOR_TINT), 0);
        lv_obj_set_style_bg_opa(security_label, LV_OPA_COVER, 0);
    }
}

static void device_info_row(lv_obj_t *parent, const char *name, const char *value)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), 46);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
    lv_obj_t *name_label = settings_label(row, name, &ui_font_chinese_24_4,
                                          SETTINGS_COLOR_MUTED);
    lv_obj_align(name_label, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *value_label = settings_label(row, value, &ui_font_chinese_24_4,
                                           SETTINGS_COLOR_TEXT);
    lv_obj_align(value_label, LV_ALIGN_RIGHT_MID, 0, 0);
}

static void settings_create_device(void)
{
    lv_obj_t *card = settings_card(ui.content);
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_row(card, 4, 0);
    settings_label(card, "设备信息", &ui_font_chinese_24_4, SETTINGS_COLOR_TEXT);
    device_info_row(card, "设备", "DevBox");
    device_info_row(card, "主控", "STM32H743XIH6");
    device_info_row(card, "屏幕", "800 x 480 RGB565");
    device_info_row(card, "ROM", "2 MB Flash + 8 MB QSPI");
    device_info_row(card, "RAM", "1 MB SRAM + 32 MB SDRAM");
}

static void settings_create_version(void)
{
    char version[32];
    lv_obj_t *card = settings_card(ui.content);
    lv_obj_set_height(card, 268);
    settings_label(card, "组件版本", &ui_font_chinese_24_4, SETTINGS_COLOR_TEXT);
    device_info_row(card, "FreeRTOS", tskKERNEL_VERSION_NUMBER);
    device_info_row(card, "FatFs", "R0.16");
    snprintf(version, sizeof(version), "%u.%u.%u",
             LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
    device_info_row(card, "LVGL", version);
}

static void settings_show_category(settings_category_t category)
{
    ui.category = category;
    settings_service_get_snapshot(&ui.settings);
    wifi_service_get_snapshot(&ui.wifi);
    lv_obj_clean(ui.content);
    ui.brightness_slider = NULL;
    ui.volume_slider = NULL;
    for (uint8_t i = 0; i < SETTINGS_CATEGORY_COUNT; i++)
    {
        if (i == category) lv_obj_add_state(ui.category_buttons[i], LV_STATE_CHECKED);
        else lv_obj_clear_state(ui.category_buttons[i], LV_STATE_CHECKED);
    }
    categories[category].create();
}

static void category_clicked(lv_event_t *event)
{
    settings_show_category((settings_category_t)(uintptr_t)lv_event_get_user_data(event));
}

static void settings_close(lv_event_t *event)
{
    (void)event;
    lv_obj_del(ui.root);
}

static void settings_refresh(lv_timer_t *timer)
{
    (void)timer;
    settings_snapshot_t settings;
    wifi_service_snapshot_t wifi;
    settings_service_get_snapshot(&settings);
    wifi_service_get_snapshot(&wifi);
    if (settings.version != ui.settings.version)
    {
        ui.settings = settings;
        if (ui.brightness_slider != NULL &&
            !lv_obj_has_state(ui.brightness_slider, LV_STATE_PRESSED))
        {
            lv_slider_set_value(ui.brightness_slider, settings.brightness, LV_ANIM_OFF);
            lv_label_set_text_fmt(ui.brightness_value, "%u%%", settings.brightness);
        }
        if (ui.volume_slider != NULL &&
            !lv_obj_has_state(ui.volume_slider, LV_STATE_PRESSED))
        {
            lv_slider_set_value(ui.volume_slider, settings.volume, LV_ANIM_OFF);
            lv_label_set_text_fmt(ui.volume_value, "%u%%", settings.volume);
            lv_label_set_text(ui.mute_label, settings.volume == 0U ? "取消静音" : "静音");
        }
    }
    if (wifi.version != ui.wifi.version && ui.category == SETTINGS_WIFI &&
        ui.wifi_dialog == NULL)
    {
        settings_show_category(SETTINGS_WIFI);
    }
}

void ui_settings_create(lv_obj_t *parent)
{
    if (ui.root != NULL) return;
    settings_service_get_snapshot(&ui.settings);
    wifi_service_get_snapshot(&ui.wifi);
    ui.root = lv_obj_create(parent);
    lv_obj_set_size(ui.root, lv_pct(100), lv_pct(92));
    lv_obj_align(ui.root, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(ui.root, lv_color_hex(SETTINGS_COLOR_BG), 0);
    lv_obj_set_style_border_width(ui.root, 0, 0);
    lv_obj_set_style_radius(ui.root, 0, 0);
    lv_obj_set_style_pad_all(ui.root, 0, 0);
    lv_obj_clear_flag(ui.root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(ui.root, settings_root_deleted, LV_EVENT_DELETE, NULL);

    lv_obj_t *header = lv_obj_create(ui.root);
    lv_obj_set_size(header, 784, 42);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, 8);
    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *title = settings_label(header, "设置", &ui_font_chinese_24_4,
                                     0xE91E63);
    /* 与串口 App 一致：页面左边距 8px，标题栏内部再留 10px。 */
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_t *close = lv_btn_create(header);
    lv_obj_remove_style_all(close);
    lv_obj_set_size(close, 112, 38);
    lv_obj_align(close, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_opa(close, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(close, lv_color_white(), 0);
    lv_obj_set_style_bg_color(close, lv_palette_main(LV_PALETTE_RED), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(close, lv_color_hex(0xEDF1F5), LV_STATE_DISABLED);
    lv_obj_set_style_border_width(close, 1, 0);
    lv_obj_set_style_border_color(close, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
    lv_obj_set_style_radius(close, 6, 0);
    lv_obj_set_style_pad_all(close, 3, 0);
    lv_obj_set_style_text_color(close, lv_color_hex(SETTINGS_COLOR_TEXT), 0);
    lv_obj_set_style_text_color(close, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(close, lv_color_hex(0xA5AFBC), LV_STATE_DISABLED);
    lv_obj_set_style_text_font(close, &ui_font_chinese_24_4, 0);
    lv_obj_add_event_cb(close, settings_close, LV_EVENT_CLICKED, NULL);
    lv_obj_t *close_label = lv_label_create(close);
    lv_label_set_text(close_label, "返回主页");
    lv_obj_center(close_label);

    lv_obj_t *sidebar = lv_obj_create(ui.root);
    lv_obj_set_size(sidebar, 218, 376);
    lv_obj_align(sidebar, LV_ALIGN_BOTTOM_LEFT, 8, -8);
    lv_obj_set_style_bg_color(sidebar, lv_color_white(), 0);
    lv_obj_set_style_border_width(sidebar, 1, 0);
    lv_obj_set_style_border_color(sidebar, lv_color_hex(SETTINGS_COLOR_BORDER), 0);
    lv_obj_set_style_radius(sidebar, 8, 0);
    lv_obj_set_style_pad_all(sidebar, 12, 0);
    lv_obj_set_style_pad_row(sidebar, 8, 0);
    lv_obj_set_flex_flow(sidebar, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(sidebar, LV_OBJ_FLAG_SCROLLABLE);
    for (uint8_t i = 0; i < SETTINGS_CATEGORY_COUNT; i++)
    {
        lv_obj_t *button = lv_btn_create(sidebar);
        ui.category_buttons[i] = button;
        lv_obj_set_size(button, lv_pct(100), 50);
        lv_obj_set_style_bg_color(button, lv_color_white(), 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(SETTINGS_COLOR_TINT), LV_STATE_CHECKED);
        lv_obj_set_style_border_width(button, 1, LV_STATE_CHECKED);
        lv_obj_set_style_border_color(button, lv_color_hex(0xC4DBF4), LV_STATE_CHECKED);
        lv_obj_set_style_shadow_width(button, 0, 0);
        lv_obj_set_style_radius(button, 10, 0);
        lv_obj_add_flag(button, LV_OBJ_FLAG_CHECKABLE);
        lv_obj_add_event_cb(button, category_clicked, LV_EVENT_CLICKED,
                            (void *)(uintptr_t)i);
        lv_obj_t *symbol = settings_label(button, categories[i].symbol,
                                           &ui_font_chinese_24_4, SETTINGS_COLOR_BLUE);
        /* 字形宽度各异，统一放入 30px 槽中居中，中心始终在同一竖线上。 */
        lv_obj_set_width(symbol, 30);
        lv_obj_set_style_text_align(symbol, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(symbol, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_t *name = settings_label(button, categories[i].name,
                                        &ui_font_chinese_24_4, SETTINGS_COLOR_TEXT);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 38, 0);
    }

    ui.content = lv_obj_create(ui.root);
    lv_obj_set_size(ui.content, 558, 376);
    lv_obj_align(ui.content, LV_ALIGN_BOTTOM_RIGHT, -8, -8);
    lv_obj_set_style_bg_opa(ui.content, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ui.content, 0, 0);
    lv_obj_set_style_radius(ui.content, 0, 0);
    lv_obj_set_style_pad_all(ui.content, 0, 0);
    lv_obj_set_style_pad_row(ui.content, 8, 0);
    lv_obj_set_flex_flow(ui.content, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(ui.content, LV_OBJ_FLAG_SCROLLABLE);

    settings_show_category(SETTINGS_DISPLAY);
    ui.refresh_timer = lv_timer_create(settings_refresh, 250, NULL);
}
