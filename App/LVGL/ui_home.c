#include "ui_home.h"
#include "ui_status_bar.h"
#include "wallpaper_service.h"
#include "ui_wallpapers.h"
#include <stdio.h>   // snprintf()、sprintf()
#include "wifi_service_port.h"
#include "ui_calendar.h"
#include "ui_weather.h"
#include "weather_service.h"
#include "ui_uart_terminal.h"
#include "ui_file_manager.h"
#include "ui_calculator.h"
#include "ui_clock.h"
#include "ui_shortcut_console.h"
#include "ui_daplink.h"
#include "ui_pc_monitor.h"
#include "ui_music.h"
#include "ui_settings.h"
#include "ui_quick_panel.h"
#include "system_monitor.h"
#include "ui_images.h"
#include "ui_fonts.h"

#define HOME_UI_BG_COLOR          0xF5F7FA
#define HOME_UI_CARD_COLOR        0xFFFFFF
#define HOME_UI_TEXT_COLOR        0x243247
#define HOME_UI_MUTED_COLOR       0x69788B
#define HOME_UI_BORDER_COLOR      0xE4EAF1
#define HOME_UI_PRESSED_COLOR     0xE6F0FF
#define HOME_UI_DISABLED_TEXT     0xA5AFBC
#define HOME_UI_PRIMARY_BLUE      0x2196F3
#define HOME_WEATHER_ICON_SIZE    72U

typedef enum
{
    APP_UART_TERMINAL = 0,
    APP_FILE_MANAGER,
    APP_SETTINGS,
    APP_MUSIC,
    APP_DAPLINK,
    APP_WEATHER,
    APP_CALENDAR,
    APP_CALCULATOR,
    APP_PC_MONITOR,
    APP_CLOCK,
    APP_SHORTCUT_CONSOLE,
    APP_COUNT
} ui_home_app_id_t;

typedef struct
{
    const char *name;
    const char *fallback_icon;
    const lv_img_dsc_t *icon;
    bool enabled;
    uint8_t grid_column;
    uint8_t grid_row;
} ui_home_app_descriptor_t;

/*
 * 应用名称、图标和可用状态集中定义，避免每个入口分别设置样式后逐渐失去一致性。
 * 尚未实现页面入口的应用保持可见但禁用，让用户能够区分“预留功能”和“可用功能”。
 */
static const ui_home_app_descriptor_t app_descriptors[APP_COUNT] =
{
    [APP_CLOCK] = {"时间", "TIME", &ui_img_icon_time, true, 3, 1},
    [APP_SHORTCUT_CONSOLE] = {"快捷键", "USB", &ui_img_icon_keyboard, true, 4, 1},
    [APP_UART_TERMINAL] = {"串口助手",     "UART",  &ui_img_icon_uart,     true,  0, 0},
    [APP_FILE_MANAGER]  = {"文件管理",     "FILE",  &ui_img_icon_filemanager, true,  1, 0},
    [APP_SETTINGS]      = {"设置",         "SET",   &ui_img_icon_setting,  true,  5, 0},
    [APP_MUSIC]         = {"音乐",         "MUSIC", &ui_img_icon_music,    true, 0, 1},
    [APP_DAPLINK]       = {"DAP Link",     "DAP",   &ui_img_icon_daplink,  true,  1, 1},
    [APP_WEATHER]       = {"天气",         "WEA",   &ui_img_icon_weather,  true,  2, 0},
    [APP_CALENDAR]      = {"日历",         "CAL",   &ui_img_icon_calendar, true,  3, 0},
    [APP_CALCULATOR]    = {"计算器",       "CALC",  &ui_img_icon_calculator, true, 4, 0},
    [APP_PC_MONITOR]    = {"电脑监视",     "PC",    &ui_img_icon_monitor,  true,  2, 1},
};

typedef struct
{
    lv_obj_t *button;
    lv_obj_t *button_icon;
    lv_obj_t *button_icon_img;
    lv_obj_t *button_icon_label;
    lv_obj_t *button_label;
} ui_home_app_item_t; // 应用启动器结构体

typedef struct
{
    lv_obj_t* root_obj;                   // 一级根对象
    lv_obj_t* system_status_bar;          // 二级状态栏
    lv_obj_t *status_bar_background;      // 全宽顶部底衬，不受桌面网格边距影响
    lv_obj_t *status_bar_touch_area;      // 覆盖屏幕顶部边缘的透明下拉触摸区
    lv_point_t pull_start;
    bool pulling;
    lv_obj_t* datetime_weather;           // 二级时间和天气面板
    lv_obj_t* app_launcher;               // 二级应用启动器
    uint32_t wallpaper_version;
    bool wallpaper_ready;
    lv_obj_t* status_bar_cpu_usage_label; // 三级
    lv_obj_t* status_bar_cpu_ram_divider; // CPU与RAM分隔线
    lv_obj_t* status_bar_ram_usage_label; // 三级
    lv_obj_t* status_bar_ram_fps_divider; // RAM与FPS分隔线
    lv_obj_t* status_bar_fps_label;       // 三级
    lv_obj_t* status_bar_wifi_icon;       // 三级
    lv_obj_t* status_bar_time_label;      // 三级
    lv_obj_t* time_group;                 // 左侧时间和日期信息组
    lv_obj_t* datetime_divider;            // 时间与天气之间的分隔线
    lv_obj_t* weather_group;              // 右侧当前天气信息组
    lv_obj_t* tw_time_label;              // 三级
    lv_obj_t* tw_date_label;              // 三级
    lv_obj_t* tw_weather_icon;            // 三级
    lv_obj_t* tw_temperature_label;       // 当前温度数值
    lv_obj_t *tw_temperature_unit;        // 与温度一起切换配色，字号保持不变
    lv_obj_t* tw_weather_text_label;      // 当前天气现象
    lv_timer_t* refresh_timer;            // 定时器
    lv_style_t style_btn_normal;          // 样式，按钮正常样式
    lv_style_t style_btn_pressed;         // 样式，按钮按下样式
    lv_style_t style_btn_disabled;        // 样式，尚未开放的应用
    ui_home_app_item_t app_items[APP_COUNT]; // 三级，App结构体数组
} ui_home_context_t;

static ui_home_context_t home_context = {0};

static void ui_home_create_status_bar(lv_obj_t *parent);
static void ui_home_create_datetime_weather_panel(lv_obj_t *parent);
static void ui_home_create_app_launcher(lv_obj_t *parent);
static void ui_home_app_click_event_cb(lv_event_t *event);
static void ui_home_refresh_timer_cb(lv_timer_t* t);
static void ui_home_format_date(char* out, uint8_t month, uint8_t date, uint8_t weekday);
static void ui_home_format_time(char* out, uint8_t hour, uint8_t minute);
static lv_obj_t *ui_home_create_root(lv_obj_t *parent);
static lv_obj_t *ui_home_create_status_divider(lv_obj_t *parent);
static void ui_home_configure_layout(void);
static void ui_home_update_system_monitor(void);
static void ui_home_update_wifi_icon(void)
{
    wifi_service_snapshot_t wifi;
    wifi_service_get_snapshot(&wifi);
    bool dark = ui_status_bar_uses_light_text();
    lv_obj_set_style_text_color(home_context.status_bar_wifi_icon,
        lv_color_hex(dark ? 0xFFFFFF : (wifi.connected ? HOME_UI_PRIMARY_BLUE : 0xA5AFBC)), 0);
    lv_obj_set_style_text_opa(home_context.status_bar_wifi_icon,
        dark && !wifi.connected ? LV_OPA_60 : LV_OPA_COVER, 0);
}

static void ui_home_update_status_colors(lv_event_t *event)
{
    LV_UNUSED(event);
    bool dark = ui_status_bar_uses_light_text();
    lv_color_t text = lv_color_hex(dark ? 0xFFFFFF : HOME_UI_MUTED_COLOR);
    lv_obj_set_style_text_color(home_context.status_bar_cpu_usage_label, text, 0);
    lv_obj_set_style_text_color(home_context.status_bar_ram_usage_label, text, 0);
    lv_obj_set_style_text_color(home_context.status_bar_fps_label, text, 0);
    lv_obj_set_style_text_color(home_context.status_bar_time_label,
        dark ? lv_color_white() : lv_color_hex(HOME_UI_PRIMARY_BLUE), 0);
    lv_obj_t *dividers[] = {home_context.status_bar_cpu_ram_divider,
                            home_context.status_bar_ram_fps_divider};
    for (unsigned i = 0; i < 2; i++)
    {
        lv_obj_set_style_bg_color(dividers[i], text, 0);
        lv_obj_set_style_bg_opa(dividers[i], dark ? (lv_opa_t)64 : LV_OPA_70, 0);
    }
    ui_home_update_wifi_icon();
}
static void ui_home_status_bar_event_cb(lv_event_t *event);

static void ui_home_status_bar_event_cb(lv_event_t *event)
{
    lv_indev_t *input = lv_indev_get_act();
    if (input == NULL) return;
    lv_event_code_t code = lv_event_get_code(event);
    lv_point_t point;
    lv_indev_get_point(input, &point);
    if (code == LV_EVENT_PRESSED) {
        home_context.pull_start = point;
        home_context.pulling = false;
    } else if (code == LV_EVENT_PRESSING) {
        lv_coord_t dy = point.y - home_context.pull_start.y;
        lv_coord_t dx = point.x - home_context.pull_start.x;
        /* 累计位移判定，无需快速甩动；首个有效触点从顶部区域开始即可。 */
        if (!home_context.pulling && dy > 6 && dy > LV_ABS(dx))
            home_context.pulling = ui_quick_panel_drag_begin(lv_scr_act());
        if (home_context.pulling) ui_quick_panel_drag_update(dy);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (home_context.pulling) ui_quick_panel_drag_end();
        home_context.pulling = false;
    }
}

static void ui_home_touch_area_deleted(lv_event_t *event)
{
    (void)event;
    lv_obj_del(home_context.status_bar_touch_area);
    home_context.status_bar_touch_area = NULL;
}

static lv_obj_t *ui_home_create_status_divider(lv_obj_t *parent)
{
    lv_obj_t *divider = lv_obj_create(parent);

    /* 分隔线与24px文字等高，适度加粗以保证在LCD上清晰可见。 */
    lv_obj_set_size(divider, 2, 24);
    lv_obj_clear_flag(divider, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(divider, lv_color_hex(HOME_UI_MUTED_COLOR), 0);
    lv_obj_set_style_bg_opa(divider, LV_OPA_70, 0);
    lv_obj_set_style_border_width(divider, 0, 0);
    lv_obj_set_style_radius(divider, 1, 0);
    lv_obj_set_style_pad_all(divider, 0, 0);

    return divider;
}

// 创建主页-状态栏
static void ui_home_create_status_bar(lv_obj_t *parent)
{
    char time_str[6] = {0};
    time_service_datetime_t datetime = {0};
    time_service_get_datetime(&datetime); // 从RTC读取日期和时间

    // App 从屏幕高度的 8% 处开始，底衬覆盖其上方整条区域，不留圆角缺口。
    home_context.status_bar_background = lv_obj_create(parent);
    lv_obj_remove_style_all(home_context.status_bar_background);
    lv_obj_add_flag(home_context.status_bar_background, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_clear_flag(home_context.status_bar_background, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(home_context.status_bar_background, -8, -8);
    lv_obj_set_size(home_context.status_bar_background,
                   lv_disp_get_hor_res(NULL), ui_status_bar_get_height(lv_disp_get_ver_res(NULL)));
    lv_obj_set_style_bg_color(home_context.status_bar_background, lv_color_white(), 0);
    lv_obj_set_style_radius(home_context.status_bar_background, 0, 0);
    ui_status_bar_bind(home_context.status_bar_background);

    home_context.system_status_bar = lv_obj_create(parent);
    /* 手势必须停在状态栏，否则 LVGL 会直接交给更上层的根对象。 */
    lv_obj_clear_flag(home_context.system_status_bar,
                      LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_opa(home_context.system_status_bar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(home_context.system_status_bar, 0, 0);
    lv_obj_set_style_radius(home_context.system_status_bar, 0, 0);
    /* 左侧与各App标题统一从屏幕18px处起始，右侧间距保持不变。 */
    lv_obj_set_style_pad_left(home_context.system_status_bar, 10, 0);
    lv_obj_set_style_pad_right(home_context.system_status_bar, 0, 0);
    lv_obj_set_style_pad_ver(home_context.system_status_bar, 0, 0);
    lv_obj_set_style_pad_column(home_context.system_status_bar, 6, 0);
    lv_obj_add_flag(home_context.system_status_bar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(home_context.system_status_bar,
                        ui_home_status_bar_event_cb, LV_EVENT_ALL, NULL);

    /* 状态栏有 8px 页面边距；独立触摸区覆盖 y=0..37，且不遮挡 App 顶栏。 */
    home_context.status_bar_touch_area = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(home_context.status_bar_touch_area);
    lv_obj_set_size(home_context.status_bar_touch_area, lv_pct(100),
                   ui_status_bar_get_height(lv_disp_get_ver_res(NULL)));
    lv_obj_set_pos(home_context.status_bar_touch_area, 0, 0);
    lv_obj_clear_flag(home_context.status_bar_touch_area,
                      LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(home_context.status_bar_touch_area,
                    LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK | LV_OBJ_FLAG_FLOATING);
    lv_obj_add_event_cb(home_context.status_bar_touch_area,
                        ui_home_status_bar_event_cb, LV_EVENT_ALL, NULL);
    lv_obj_add_event_cb(home_context.system_status_bar,
                        ui_home_touch_area_deleted, LV_EVENT_DELETE, NULL);

    home_context.status_bar_cpu_usage_label = lv_label_create(home_context.system_status_bar);
    lv_obj_set_style_text_font(home_context.status_bar_cpu_usage_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.status_bar_cpu_usage_label,
                                lv_color_hex(HOME_UI_MUTED_COLOR), 0);
    /* C比中文标题少2px左侧字形留白，整组右移后按可见笔画对齐。 */
    lv_obj_set_style_translate_x(home_context.status_bar_cpu_usage_label, 2, 0);
    lv_label_set_text(home_context.status_bar_cpu_usage_label, "CPU:--%");

    home_context.status_bar_cpu_ram_divider =
        ui_home_create_status_divider(home_context.system_status_bar);
    lv_obj_set_style_translate_x(home_context.status_bar_cpu_ram_divider, -10, 0);

    home_context.status_bar_ram_usage_label = lv_label_create(home_context.system_status_bar);
    lv_obj_set_style_text_font(home_context.status_bar_ram_usage_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.status_bar_ram_usage_label,
                                lv_color_hex(HOME_UI_MUTED_COLOR), 0);
    lv_obj_set_style_translate_x(home_context.status_bar_ram_usage_label, -10, 0);
    lv_label_set_text(home_context.status_bar_ram_usage_label, "RAM:--%");

    home_context.status_bar_ram_fps_divider =
        ui_home_create_status_divider(home_context.system_status_bar);
    lv_obj_set_style_translate_x(home_context.status_bar_ram_fps_divider, -10, 0);

    home_context.status_bar_fps_label = lv_label_create(home_context.system_status_bar);
    lv_obj_set_style_text_font(home_context.status_bar_fps_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.status_bar_fps_label,
                                lv_color_hex(HOME_UI_MUTED_COLOR), 0);
    /* FPS保留相对整组额外左移12px的视觉调整。 */
    lv_obj_set_style_translate_x(home_context.status_bar_fps_label, -22, 0);
    lv_label_set_text(home_context.status_bar_fps_label, "FPS:--");

    home_context.status_bar_wifi_icon = lv_label_create(home_context.system_status_bar);
    lv_obj_set_style_text_font(home_context.status_bar_wifi_icon, &ui_font_chinese_24_4, 0);
    lv_label_set_text(home_context.status_bar_wifi_icon, LV_SYMBOL_WIFI);
    /* 字符图标以蓝色/灰色表示连接状态，创建时即同步。 */
    ui_home_update_wifi_icon();

    home_context.status_bar_time_label = lv_label_create(home_context.system_status_bar);
    lv_obj_set_style_text_font(home_context.status_bar_time_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.status_bar_time_label,
                                lv_color_hex(HOME_UI_PRIMARY_BLUE), 0);
    ui_home_format_time(time_str, datetime.hour, datetime.minute); // 格式化时间，例如: "23:09"
    time_str[5] = '\0'; // 手动补上结束符
    lv_label_set_text(home_context.status_bar_time_label, time_str); // 把读取到的RTC时间，刷新显示到主界面

    /* 三个指标占用相同宽度，使两条分隔线左右间距完全一致。 */
    static const lv_coord_t status_grid_cols[] = {
        96, 2, 96, 2, 96, LV_GRID_FR(1),
        LV_GRID_CONTENT, 64,
        LV_GRID_TEMPLATE_LAST
    };
    static const lv_coord_t status_grid_rows[] = { LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST };
    lv_obj_set_grid_dsc_array(home_context.system_status_bar, status_grid_cols, status_grid_rows);
    lv_obj_set_grid_cell(home_context.status_bar_cpu_usage_label,
                         LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_set_grid_cell(home_context.status_bar_cpu_ram_divider,
                         LV_GRID_ALIGN_CENTER, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_set_grid_cell(home_context.status_bar_ram_usage_label,
                         LV_GRID_ALIGN_CENTER, 2, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_set_grid_cell(home_context.status_bar_ram_fps_divider,
                         LV_GRID_ALIGN_CENTER, 3, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_set_grid_cell(home_context.status_bar_fps_label,
                         LV_GRID_ALIGN_CENTER, 4, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_set_grid_cell(home_context.status_bar_wifi_icon,
                         LV_GRID_ALIGN_END, 6, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    /* WiFi 图标向左移动，和右侧时间拉开距离，避免拥挤。 */
    lv_obj_set_style_translate_x(home_context.status_bar_wifi_icon, -6, 0);
    lv_obj_set_grid_cell(home_context.status_bar_time_label,
                         LV_GRID_ALIGN_STRETCH, 7, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    /* 时间列固定宽度并左对齐，数字宽度变化时左边缘不再跳动。 */
    lv_obj_set_width(home_context.status_bar_time_label, 64);
    lv_obj_set_style_text_align(home_context.status_bar_time_label, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_long_mode(home_context.status_bar_time_label, LV_LABEL_LONG_CLIP);
    /* 固定列内右侧留白较多，整体右移使时间右缘贴近“返回主页”按钮。 */
    lv_obj_set_style_translate_x(home_context.status_bar_time_label, 6, 0);
    lv_obj_add_event_cb(home_context.status_bar_background,
                        ui_home_update_status_colors, LV_EVENT_VALUE_CHANGED, NULL);
    ui_home_update_status_colors(NULL);
}

static void ui_home_set_weather_icon(uint8_t weather_code)
{
    lv_obj_t *icon = home_context.tw_weather_icon;
    const lv_img_dsc_t *source = ui_weather_img_get(weather_code);
    uint32_t longest_side = LV_MAX(source->header.w, source->header.h);
    uint16_t zoom = LV_IMG_ZOOM_NONE;

    if (longest_side > HOME_WEATHER_ICON_SIZE)
    {
        zoom = (uint16_t)(HOME_WEATHER_ICON_SIZE * LV_IMG_ZOOM_NONE / longest_side);
    }
    if (lv_img_get_src(icon) == source && lv_img_get_zoom(icon) == zoom)
    {
        return;
    }

    lv_img_set_src(icon, source);
    lv_img_set_zoom(icon, zoom);
    lv_obj_refresh_self_size(icon);
}

// 创建主页-时间和天气面板
static void ui_home_create_datetime_weather_panel(lv_obj_t *parent)
{
    char time_str[6] = {0};
    char date_str[32] = {0};
    time_service_datetime_t datetime = {0};
    lv_obj_t *weather_icon_slot;
    lv_obj_t *weather_info;
    lv_obj_t *temperature_row;
    time_service_get_datetime(&datetime); // 从RTC读取日期和时间

    home_context.datetime_weather = lv_obj_create(parent);
    // 时间和天气直接叠在壁纸上，容器只承担布局，不绘制卡片背景。
    lv_obj_clear_flag(home_context.datetime_weather, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(home_context.datetime_weather, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(home_context.datetime_weather, 0, 0);
    lv_obj_set_style_radius(home_context.datetime_weather, 0, 0);
    lv_obj_set_style_pad_all(home_context.datetime_weather, 0, 0);

    home_context.time_group = lv_obj_create(home_context.datetime_weather);
    lv_obj_clear_flag(home_context.time_group, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(home_context.time_group, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(home_context.time_group, 0, 0);
    lv_obj_set_style_pad_left(home_context.time_group, 32, 0);
    lv_obj_set_style_pad_right(home_context.time_group, 12, 0);
    lv_obj_set_style_pad_ver(home_context.time_group, 0, 0);
    lv_obj_set_style_pad_row(home_context.time_group, 8, 0);
    lv_obj_set_flex_flow(home_context.time_group, LV_FLEX_FLOW_COLUMN);
    /* 时间与日期采用固定间距，日期长度变化时上下位置保持稳定。 */
    lv_obj_set_flex_align(home_context.time_group,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER);

    home_context.tw_time_label = lv_label_create(home_context.time_group);
    lv_obj_set_style_text_font(home_context.tw_time_label, &ui_font_chinese_72_4, 0);
    lv_obj_set_style_text_color(home_context.tw_time_label,
                                lv_color_hex(HOME_UI_PRIMARY_BLUE), 0);
    time_str[5] = 0; // 结束符
    ui_home_format_time(time_str, datetime.hour, datetime.minute); // 格式化时间，例如: "23:09"
    lv_label_set_text(home_context.tw_time_label, time_str);

    home_context.tw_date_label = lv_label_create(home_context.time_group);
    lv_obj_set_style_text_font(home_context.tw_date_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.tw_date_label,
                                lv_color_hex(HOME_UI_MUTED_COLOR), 0);
    ui_home_format_date(date_str, datetime.month, datetime.day, datetime.weekday); // 格式化日期，例如："9月22日 周二"
    lv_label_set_text(home_context.tw_date_label, date_str);

    home_context.datetime_divider = lv_obj_create(home_context.datetime_weather);
    lv_obj_clear_flag(home_context.datetime_divider, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(home_context.datetime_divider, 1, 72);
    lv_obj_set_style_bg_color(home_context.datetime_divider,
                              lv_color_hex(HOME_UI_BORDER_COLOR), 0);
    lv_obj_set_style_bg_opa(home_context.datetime_divider, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(home_context.datetime_divider, 0, 0);
    lv_obj_set_style_pad_all(home_context.datetime_divider, 0, 0);
    lv_obj_set_style_radius(home_context.datetime_divider, 0, 0);

    home_context.weather_group = lv_obj_create(home_context.datetime_weather);
    lv_obj_clear_flag(home_context.weather_group, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(home_context.weather_group, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(home_context.weather_group, 0, 0);
    lv_obj_set_style_pad_all(home_context.weather_group, 0, 0);
    lv_obj_set_style_pad_column(home_context.weather_group, 18, 0);
    lv_obj_set_flex_flow(home_context.weather_group, LV_FLEX_FLOW_ROW);
    /* 图标与天气信息横向排列，充分利用卡片宽度并强化信息层级。 */
    lv_obj_set_flex_align(home_context.weather_group,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    /* 固定图标槽尺寸，避免不同天气图片尺寸造成文字位置跳动。 */
    weather_icon_slot = lv_obj_create(home_context.weather_group);
    lv_obj_clear_flag(weather_icon_slot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(weather_icon_slot, HOME_WEATHER_ICON_SIZE, HOME_WEATHER_ICON_SIZE);
    lv_obj_set_style_bg_opa(weather_icon_slot, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(weather_icon_slot, 0, 0);
    lv_obj_set_style_pad_all(weather_icon_slot, 0, 0);
    home_context.tw_weather_icon = lv_img_create(weather_icon_slot);
    lv_img_set_size_mode(home_context.tw_weather_icon, LV_IMG_SIZE_MODE_REAL);
    lv_obj_set_size(home_context.tw_weather_icon, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    ui_home_set_weather_icon(99U); // 默认显示未知图标N/A
    lv_obj_center(home_context.tw_weather_icon);

    weather_info = lv_obj_create(home_context.weather_group);
    lv_obj_clear_flag(weather_info, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(weather_info, 110, 82);
    lv_obj_set_style_bg_opa(weather_info, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(weather_info, 0, 0);
    lv_obj_set_style_pad_all(weather_info, 0, 0);
    lv_obj_set_style_pad_row(weather_info, 4, 0);
    lv_obj_set_flex_flow(weather_info, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(weather_info, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);

    /* 温度数值和单位分开使用字体，既突出数值又确保“℃”字形完整。 */
    temperature_row = lv_obj_create(weather_info);
    lv_obj_clear_flag(temperature_row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(temperature_row, lv_pct(100), 42);
    lv_obj_set_style_bg_opa(temperature_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(temperature_row, 0, 0);
    lv_obj_set_style_pad_all(temperature_row, 0, 0);
    lv_obj_set_style_pad_column(temperature_row, 2, 0);
    lv_obj_set_flex_flow(temperature_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(temperature_row, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);

    home_context.tw_temperature_label = lv_label_create(temperature_row);
    lv_obj_set_style_text_font(home_context.tw_temperature_label, &ui_font_chinese_32_4, 0);
    lv_obj_set_style_text_color(home_context.tw_temperature_label,
                                lv_color_hex(HOME_UI_PRIMARY_BLUE), 0);
    lv_label_set_text(home_context.tw_temperature_label, "16");

    home_context.tw_temperature_unit = lv_label_create(temperature_row);
    lv_obj_set_style_text_font(home_context.tw_temperature_unit, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.tw_temperature_unit, lv_color_hex(HOME_UI_PRIMARY_BLUE), 0);
    lv_label_set_text(home_context.tw_temperature_unit, "℃");

    home_context.tw_weather_text_label = lv_label_create(weather_info);
    lv_obj_set_style_text_font(home_context.tw_weather_text_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.tw_weather_text_label,
                                lv_color_hex(HOME_UI_MUTED_COLOR), 0);
    lv_label_set_text(home_context.tw_weather_text_label, "晴");
    lv_obj_set_width(home_context.tw_weather_text_label, lv_pct(100));
    lv_label_set_long_mode(home_context.tw_weather_text_label, LV_LABEL_LONG_DOT);

    /*
     * 使用一张完整卡片承载时间和天气：左侧突出时间，右侧横向组合图标与天气信息。
     * 中间的 1px 分隔线只负责建立视觉分区，避免两张独立卡片产生割裂感。
     */
    static const lv_coord_t time_weather_grid_cols[] = {
        LV_GRID_FR(5), 1, LV_GRID_FR(4), LV_GRID_TEMPLATE_LAST
    };
    static const lv_coord_t time_weather_grid_rows[] = {
        LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
    };
    lv_obj_set_grid_dsc_array(home_context.datetime_weather, time_weather_grid_cols, time_weather_grid_rows);
    lv_obj_set_grid_cell(home_context.time_group,
                         LV_GRID_ALIGN_STRETCH, 0, 1,
                         LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_set_grid_cell(home_context.datetime_divider,
                         LV_GRID_ALIGN_CENTER, 1, 1,
                         LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_set_grid_cell(home_context.weather_group,
                         LV_GRID_ALIGN_STRETCH, 2, 1,
                         LV_GRID_ALIGN_STRETCH, 0, 1);
}

// 创建主页-应用启动器
static void ui_home_create_app_launcher(lv_obj_t *parent)
{
    home_context.app_launcher = lv_obj_create(parent);
    lv_obj_clear_flag(home_context.app_launcher, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(home_context.app_launcher, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(home_context.app_launcher, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(home_context.app_launcher, 0, 0);
    lv_obj_set_style_pad_all(home_context.app_launcher, 0, 0);
    lv_obj_set_style_pad_gap(home_context.app_launcher, 8, 0);

    /* 800×480 屏幕每行显示 6 个入口，第二行继续按从左到右的手机桌面顺序排列。 */
    static const lv_coord_t app_grid_cols[] = {
        LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
        LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
        LV_GRID_TEMPLATE_LAST
    };
    static const lv_coord_t app_grid_rows[] = {
        LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
    };
    lv_obj_set_grid_dsc_array(home_context.app_launcher, app_grid_cols, app_grid_rows);

    lv_style_init(&home_context.style_btn_normal);
    /* 手机桌面式入口：网格单元只负责排列图标与名称，不承担点击。 */
    lv_style_set_bg_opa(&home_context.style_btn_normal, LV_OPA_TRANSP);
    lv_style_set_border_width(&home_context.style_btn_normal, 0);
    lv_style_set_radius(&home_context.style_btn_normal, 12);
    lv_style_set_flex_flow(&home_context.style_btn_normal, LV_FLEX_FLOW_COLUMN);
    lv_style_set_pad_all(&home_context.style_btn_normal, 8);
    lv_style_set_pad_row(&home_context.style_btn_normal, 6); // 图标和文字之间的垂直间距
    lv_style_set_layout(&home_context.style_btn_normal, LV_LAYOUT_FLEX); /* 设置 Flex 布局 */
    lv_style_set_flex_main_place(&home_context.style_btn_normal, LV_FLEX_ALIGN_CENTER);
    lv_style_set_flex_cross_place(&home_context.style_btn_normal, LV_FLEX_ALIGN_CENTER);

    lv_style_init(&home_context.style_btn_pressed);
    lv_style_set_bg_opa(&home_context.style_btn_pressed, LV_OPA_COVER);
    lv_style_set_bg_color(&home_context.style_btn_pressed, lv_color_hex(HOME_UI_PRESSED_COLOR));
    lv_style_set_border_color(&home_context.style_btn_pressed,
                              lv_color_hex(HOME_UI_PRIMARY_BLUE));

    lv_style_init(&home_context.style_btn_disabled);
    lv_style_set_bg_opa(&home_context.style_btn_disabled, LV_OPA_COVER);
    lv_style_set_bg_color(&home_context.style_btn_disabled,
                          lv_color_hex(HOME_UI_CARD_COLOR));
    lv_style_set_border_color(&home_context.style_btn_disabled,
                              lv_color_hex(HOME_UI_BORDER_COLOR));

    //****************************************************************************
    home_context.app_items[APP_UART_TERMINAL].button = lv_btn_create(home_context.app_launcher);
    lv_obj_set_size(home_context.app_items[APP_UART_TERMINAL].button, 200, 123);
    lv_obj_clear_flag(home_context.app_items[APP_UART_TERMINAL].button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(home_context.app_items[APP_UART_TERMINAL].button, &home_context.style_btn_normal, 0);
    lv_obj_add_event_cb(home_context.app_items[APP_UART_TERMINAL].button, ui_home_app_click_event_cb, LV_EVENT_CLICKED, NULL);
    home_context.app_items[APP_UART_TERMINAL].button_icon = lv_obj_create(home_context.app_items[APP_UART_TERMINAL].button);
    lv_obj_set_size(home_context.app_items[APP_UART_TERMINAL].button_icon, 60, 60);
    //lv_obj_set_style_bg_color(home_context.app_items[APP_UART_TERMINAL].button_icon, lv_palette_main(LV_PALETTE_ORANGE), 0);
    lv_obj_set_style_pad_all(home_context.app_items[APP_UART_TERMINAL].button_icon, 0, 0);  // 一次性设置top/bottom/left/right四个方向为内边距为0
    lv_obj_set_style_border_width(home_context.app_items[APP_UART_TERMINAL].button_icon, 0, 0); // 不显示边框
    lv_obj_add_flag(home_context.app_items[APP_UART_TERMINAL].button_icon, LV_OBJ_FLAG_EVENT_BUBBLE);  // 让事件冒泡，点击 img 时也能触发 obj 的点击事件
#ifdef APP_USE_TEXT
    home_context.app_items[APP_UART_TERMINAL].button_icon_label = lv_label_create(home_context.app_items[APP_UART_TERMINAL].button_icon);
    lv_obj_set_style_text_font(home_context.app_items[APP_UART_TERMINAL].button_icon_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_UART_TERMINAL].button_icon_label, lv_palette_main(LV_PALETTE_BLUE), 0);
    lv_obj_center(home_context.app_items[APP_UART_TERMINAL].button_icon_label);
    lv_label_set_text(home_context.app_items[APP_UART_TERMINAL].button_icon_label, "UART");
#else
    home_context.app_items[APP_UART_TERMINAL].button_icon_img = lv_img_create(home_context.app_items[APP_UART_TERMINAL].button_icon);
    lv_img_set_src(home_context.app_items[APP_UART_TERMINAL].button_icon_img, &ui_img_icon_uart);
    lv_obj_center(home_context.app_items[APP_UART_TERMINAL].button_icon_img);
#endif
    home_context.app_items[APP_UART_TERMINAL].button_label = lv_label_create(home_context.app_items[APP_UART_TERMINAL].button);
    lv_obj_set_style_text_font(home_context.app_items[APP_UART_TERMINAL].button_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_UART_TERMINAL].button_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(home_context.app_items[APP_UART_TERMINAL].button_label, "串口调试助手");

    //****************************************************************************
    home_context.app_items[APP_FILE_MANAGER].button = lv_btn_create(home_context.app_launcher);
    lv_obj_set_size(home_context.app_items[APP_FILE_MANAGER].button, 200, 123);
    lv_obj_clear_flag(home_context.app_items[APP_FILE_MANAGER].button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(home_context.app_items[APP_FILE_MANAGER].button, &home_context.style_btn_normal, 0);
    lv_obj_add_event_cb(home_context.app_items[APP_FILE_MANAGER].button, ui_home_app_click_event_cb, LV_EVENT_CLICKED, NULL);
    home_context.app_items[APP_FILE_MANAGER].button_icon = lv_obj_create(home_context.app_items[APP_FILE_MANAGER].button);
    lv_obj_set_size(home_context.app_items[APP_FILE_MANAGER].button_icon, 60, 60);
    //lv_obj_set_style_bg_color(home_context.app_items[APP_FILE_MANAGER].button_icon, lv_palette_main(LV_PALETTE_PINK), 0);
    lv_obj_set_style_pad_all(home_context.app_items[APP_FILE_MANAGER].button_icon, 0, 0);  // 一次性设置top/bottom/left/right四个方向为内边距为0
    lv_obj_set_style_border_width(home_context.app_items[APP_FILE_MANAGER].button_icon, 0, 0); // 不显示边框
    lv_obj_add_flag(home_context.app_items[APP_FILE_MANAGER].button_icon, LV_OBJ_FLAG_EVENT_BUBBLE);  // 让事件冒泡，点击 img 时也能触发 obj 的点击事件
#ifdef APP_USE_TEXT
    home_context.app_items[APP_FILE_MANAGER].button_icon_label = lv_label_create(home_context.app_items[APP_FILE_MANAGER].button_icon);
    lv_obj_set_style_text_font(home_context.app_items[APP_FILE_MANAGER].button_icon_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_FILE_MANAGER].button_icon_label, lv_palette_main(LV_PALETTE_BLUE), 0);
    lv_obj_center(home_context.app_items[APP_FILE_MANAGER].button_icon_label);
    lv_label_set_text(home_context.app_items[APP_FILE_MANAGER].button_icon_label, "FILE");
#else
    home_context.app_items[APP_FILE_MANAGER].button_icon_img = lv_img_create(home_context.app_items[APP_FILE_MANAGER].button_icon);
    lv_img_set_src(home_context.app_items[APP_FILE_MANAGER].button_icon_img, &ui_img_icon_filemanager);
    lv_obj_center(home_context.app_items[APP_FILE_MANAGER].button_icon_img);
#endif
    home_context.app_items[APP_FILE_MANAGER].button_label = lv_label_create(home_context.app_items[APP_FILE_MANAGER].button);
    lv_obj_set_style_text_font(home_context.app_items[APP_FILE_MANAGER].button_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_FILE_MANAGER].button_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(home_context.app_items[APP_FILE_MANAGER].button_label, "文件管理");

    //****************************************************************************
    home_context.app_items[APP_SETTINGS].button = lv_btn_create(home_context.app_launcher);
    lv_obj_set_size(home_context.app_items[APP_SETTINGS].button, 200, 123);
    lv_obj_clear_flag(home_context.app_items[APP_SETTINGS].button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(home_context.app_items[APP_SETTINGS].button, &home_context.style_btn_normal, 0);
    lv_obj_add_event_cb(home_context.app_items[APP_SETTINGS].button, ui_home_app_click_event_cb, LV_EVENT_CLICKED, NULL);
    home_context.app_items[APP_SETTINGS].button_icon = lv_obj_create(home_context.app_items[APP_SETTINGS].button);
    lv_obj_set_size(home_context.app_items[APP_SETTINGS].button_icon, 60, 60);
    //lv_obj_set_style_bg_color(home_context.app_items[APP_SETTINGS].button_icon, lv_color_hex(ColorGold), 0);
    lv_obj_set_style_pad_all(home_context.app_items[APP_SETTINGS].button_icon, 0, 0);  // 一次性设置top/bottom/left/right四个方向为内边距为0
    lv_obj_set_style_border_width(home_context.app_items[APP_SETTINGS].button_icon, 0, 0); // 不显示边框
    lv_obj_add_flag(home_context.app_items[APP_SETTINGS].button_icon, LV_OBJ_FLAG_EVENT_BUBBLE);  // 让事件冒泡，点击 img 时也能触发 obj 的点击事件
#ifdef APP_USE_TEXT
    home_context.app_items[APP_SETTINGS].button_icon_label = lv_label_create(home_context.app_items[APP_SETTINGS].button_icon);
    lv_obj_set_style_text_font(home_context.app_items[APP_SETTINGS].button_icon_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_SETTINGS].button_icon_label, lv_palette_main(LV_PALETTE_BLUE), 0);
    lv_obj_center(home_context.app_items[APP_SETTINGS].button_icon_label);
    lv_label_set_text(home_context.app_items[APP_SETTINGS].button_icon_label, "SET");
#else
    home_context.app_items[APP_SETTINGS].button_icon_img = lv_img_create(home_context.app_items[APP_SETTINGS].button_icon);
    lv_img_set_src(home_context.app_items[APP_SETTINGS].button_icon_img, &ui_img_icon_setting);
    lv_obj_center(home_context.app_items[APP_SETTINGS].button_icon_img);
#endif
    home_context.app_items[APP_SETTINGS].button_label = lv_label_create(home_context.app_items[APP_SETTINGS].button);
    lv_obj_set_style_text_font(home_context.app_items[APP_SETTINGS].button_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_SETTINGS].button_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(home_context.app_items[APP_SETTINGS].button_label, "设    置");

    //****************************************************************************
    home_context.app_items[APP_MUSIC].button = lv_btn_create(home_context.app_launcher);
    lv_obj_set_size(home_context.app_items[APP_MUSIC].button, 200, 123);
    lv_obj_clear_flag(home_context.app_items[APP_MUSIC].button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(home_context.app_items[APP_MUSIC].button, &home_context.style_btn_normal, 0);
    lv_obj_add_event_cb(home_context.app_items[APP_MUSIC].button, ui_home_app_click_event_cb, LV_EVENT_CLICKED, NULL);
    home_context.app_items[APP_MUSIC].button_icon = lv_obj_create(home_context.app_items[APP_MUSIC].button);
    lv_obj_set_size(home_context.app_items[APP_MUSIC].button_icon, 60, 60);
    //lv_obj_set_style_bg_color(home_context.app_items[APP_MUSIC].button_icon, lv_color_hex(ColorMediumPurple), 0);
    lv_obj_set_style_pad_all(home_context.app_items[APP_MUSIC].button_icon, 0, 0);  // 一次性设置top/bottom/left/right四个方向为内边距为0
    lv_obj_set_style_border_width(home_context.app_items[APP_MUSIC].button_icon, 0, 0); // 不显示边框
    lv_obj_add_flag(home_context.app_items[APP_MUSIC].button_icon, LV_OBJ_FLAG_EVENT_BUBBLE);  // 让事件冒泡，点击 img 时也能触发 obj 的点击事件
#ifdef APP_USE_TEXT
    home_context.app_items[APP_MUSIC].button_icon_label = lv_label_create(home_context.app_items[APP_MUSIC].button_icon);
    lv_obj_set_style_text_font(home_context.app_items[APP_MUSIC].button_icon_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_MUSIC].button_icon_label, lv_palette_main(LV_PALETTE_BLUE), 0);
    lv_obj_center(home_context.app_items[APP_MUSIC].button_icon_label);
    lv_label_set_text(home_context.app_items[APP_MUSIC].button_icon_label, "MUSIC");
#else
    home_context.app_items[APP_MUSIC].button_icon_img = lv_img_create(home_context.app_items[APP_MUSIC].button_icon);
    lv_img_set_src(home_context.app_items[APP_MUSIC].button_icon_img, &ui_img_icon_music);
    lv_obj_center(home_context.app_items[APP_MUSIC].button_icon_img);
#endif
    home_context.app_items[APP_MUSIC].button_label = lv_label_create(home_context.app_items[APP_MUSIC].button);
    lv_obj_set_style_text_font(home_context.app_items[APP_MUSIC].button_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_MUSIC].button_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(home_context.app_items[APP_MUSIC].button_label, "音乐播放器");

    //****************************************************************************
    home_context.app_items[APP_DAPLINK].button = lv_btn_create(home_context.app_launcher);
    lv_obj_set_size(home_context.app_items[APP_DAPLINK].button, 200, 123);
    lv_obj_clear_flag(home_context.app_items[APP_DAPLINK].button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(home_context.app_items[APP_DAPLINK].button, &home_context.style_btn_normal, 0);
    lv_obj_add_event_cb(home_context.app_items[APP_DAPLINK].button, ui_home_app_click_event_cb, LV_EVENT_CLICKED, NULL);
    home_context.app_items[APP_DAPLINK].button_icon = lv_obj_create(home_context.app_items[APP_DAPLINK].button);
    lv_obj_set_size(home_context.app_items[APP_DAPLINK].button_icon, 60, 60);
    //lv_obj_set_style_bg_color(home_context.app_items[APP_DAPLINK].button_icon, lv_color_hex(ColorLightGray), 0);
    lv_obj_set_style_pad_all(home_context.app_items[APP_DAPLINK].button_icon, 0, 0);  // 一次性设置top/bottom/left/right四个方向为内边距为0
    lv_obj_set_style_border_width(home_context.app_items[APP_DAPLINK].button_icon, 0, 0); // 不显示边框
    lv_obj_add_flag(home_context.app_items[APP_DAPLINK].button_icon, LV_OBJ_FLAG_EVENT_BUBBLE);  // 让事件冒泡，点击 img 时也能触发 obj 的点击事件
#ifdef APP_USE_TEXT
    home_context.app_items[APP_DAPLINK].button_icon_label = lv_label_create(home_context.app_items[APP_DAPLINK].button_icon);
    lv_obj_set_style_text_font(home_context.app_items[APP_DAPLINK].button_icon_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_DAPLINK].button_icon_label, lv_palette_main(LV_PALETTE_BLUE), 0);
    lv_obj_center(home_context.app_items[APP_DAPLINK].button_icon_label);
    lv_label_set_text(home_context.app_items[APP_DAPLINK].button_icon_label, "DAP");
#else
    home_context.app_items[APP_DAPLINK].button_icon_img = lv_img_create(home_context.app_items[APP_DAPLINK].button_icon);
    lv_img_set_src(home_context.app_items[APP_DAPLINK].button_icon_img, &ui_img_icon_daplink);
    lv_obj_center(home_context.app_items[APP_DAPLINK].button_icon_img);
#endif
    home_context.app_items[APP_DAPLINK].button_label = lv_label_create(home_context.app_items[APP_DAPLINK].button);
    lv_obj_set_style_text_font(home_context.app_items[APP_DAPLINK].button_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_DAPLINK].button_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(home_context.app_items[APP_DAPLINK].button_label, "DAP Link");

    //****************************************************************************
    home_context.app_items[APP_WEATHER].button = lv_btn_create(home_context.app_launcher);
    lv_obj_set_size(home_context.app_items[APP_WEATHER].button, 200, 123);
    lv_obj_clear_flag(home_context.app_items[APP_WEATHER].button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(home_context.app_items[APP_WEATHER].button, &home_context.style_btn_normal, 0);
    lv_obj_add_event_cb(home_context.app_items[APP_WEATHER].button, ui_home_app_click_event_cb, LV_EVENT_CLICKED, NULL);
    home_context.app_items[APP_WEATHER].button_icon = lv_obj_create(home_context.app_items[APP_WEATHER].button);
    lv_obj_set_size(home_context.app_items[APP_WEATHER].button_icon, 60, 60);
    //lv_obj_set_style_bg_color(home_context.app_items[APP_WEATHER].button_icon, lv_color_hex(ColorAuqamarin), 0);
    lv_obj_set_style_pad_all(home_context.app_items[APP_WEATHER].button_icon, 0, 0);  // 一次性设置top/bottom/left/right四个方向为内边距为0
    lv_obj_set_style_border_width(home_context.app_items[APP_WEATHER].button_icon, 0, 0); // 不显示边框
    lv_obj_add_flag(home_context.app_items[APP_WEATHER].button_icon, LV_OBJ_FLAG_EVENT_BUBBLE);  // 让事件冒泡，点击 img 时也能触发 obj 的点击事件
#ifdef APP_USE_TEXT
    home_context.app_items[APP_WEATHER].button_icon_label = lv_label_create(home_context.app_items[APP_WEATHER].button_icon);
    lv_obj_set_style_text_font(home_context.app_items[APP_WEATHER].button_icon_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_WEATHER].button_icon_label, lv_palette_main(LV_PALETTE_BLUE), 0);
    lv_obj_center(home_context.app_items[APP_WEATHER].button_icon_label);
    lv_label_set_text(home_context.app_items[APP_WEATHER].button_icon_label, "WEA");
#else
    home_context.app_items[APP_WEATHER].button_icon_img = lv_img_create(home_context.app_items[APP_WEATHER].button_icon);
    lv_img_set_src(home_context.app_items[APP_WEATHER].button_icon_img, &ui_img_icon_weather);
    lv_obj_center(home_context.app_items[APP_WEATHER].button_icon_img);
#endif
    home_context.app_items[APP_WEATHER].button_label = lv_label_create(home_context.app_items[APP_WEATHER].button);
    lv_obj_set_style_text_font(home_context.app_items[APP_WEATHER].button_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_WEATHER].button_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(home_context.app_items[APP_WEATHER].button_label, "天    气");

    //****************************************************************************
    home_context.app_items[APP_CALENDAR].button = lv_btn_create(home_context.app_launcher);
    lv_obj_set_size(home_context.app_items[APP_CALENDAR].button, 200, 123);
    lv_obj_clear_flag(home_context.app_items[APP_CALENDAR].button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(home_context.app_items[APP_CALENDAR].button, &home_context.style_btn_normal, 0);
    lv_obj_add_event_cb(home_context.app_items[APP_CALENDAR].button, ui_home_app_click_event_cb, LV_EVENT_CLICKED, NULL);
    home_context.app_items[APP_CALENDAR].button_icon = lv_obj_create(home_context.app_items[APP_CALENDAR].button);
    lv_obj_set_size(home_context.app_items[APP_CALENDAR].button_icon, 60, 60);
    //lv_obj_set_style_bg_color(home_context.app_items[APP_CALENDAR].button_icon, lv_color_hex(ColorAuqamarin), 0);
    lv_obj_set_style_pad_all(home_context.app_items[APP_CALENDAR].button_icon, 0, 0);  // 一次性设置top/bottom/left/right四个方向为内边距为0
    lv_obj_set_style_border_width(home_context.app_items[APP_CALENDAR].button_icon, 0, 0); // 不显示边框
    lv_obj_add_flag(home_context.app_items[APP_CALENDAR].button_icon, LV_OBJ_FLAG_EVENT_BUBBLE);  // 让事件冒泡，点击 img 时也能触发 obj 的点击事件
#ifdef APP_USE_TEXT
    home_context.app_items[APP_CALENDAR].button_icon_label = lv_label_create(home_context.app_items[APP_CALENDAR].button_icon);
    lv_obj_set_style_text_font(home_context.app_items[APP_CALENDAR].button_icon_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_CALENDAR].button_icon_label, lv_palette_main(LV_PALETTE_BLUE), 0);
    lv_obj_center(home_context.app_items[APP_CALENDAR].button_icon_label);
    lv_label_set_text(home_context.app_items[APP_CALENDAR].button_icon_label, "CAL");
#else
    home_context.app_items[APP_CALENDAR].button_icon_img = lv_img_create(home_context.app_items[APP_CALENDAR].button_icon);
    lv_img_set_src(home_context.app_items[APP_CALENDAR].button_icon_img, &ui_img_icon_calendar);
    lv_obj_center(home_context.app_items[APP_CALENDAR].button_icon_img);
#endif
    home_context.app_items[APP_CALENDAR].button_label = lv_label_create(home_context.app_items[APP_CALENDAR].button);
    lv_obj_set_style_text_font(home_context.app_items[APP_CALENDAR].button_label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(home_context.app_items[APP_CALENDAR].button_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(home_context.app_items[APP_CALENDAR].button_label, "日    历");

    home_context.app_items[APP_CALCULATOR].button = lv_btn_create(home_context.app_launcher);
    lv_obj_set_size(home_context.app_items[APP_CALCULATOR].button, 200, 123);
    lv_obj_clear_flag(home_context.app_items[APP_CALCULATOR].button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(home_context.app_items[APP_CALCULATOR].button,
                     &home_context.style_btn_normal, 0);
    home_context.app_items[APP_CALCULATOR].button_icon = lv_obj_create(
        home_context.app_items[APP_CALCULATOR].button);
    lv_obj_set_style_pad_all(home_context.app_items[APP_CALCULATOR].button_icon, 0, 0);
#ifdef APP_USE_TEXT
    home_context.app_items[APP_CALCULATOR].button_icon_label = lv_label_create(
        home_context.app_items[APP_CALCULATOR].button_icon);
    lv_obj_set_style_text_font(home_context.app_items[APP_CALCULATOR].button_icon_label,
                               &ui_font_chinese_24_4, 0);
    lv_obj_center(home_context.app_items[APP_CALCULATOR].button_icon_label);
#else
    home_context.app_items[APP_CALCULATOR].button_icon_img = lv_img_create(
        home_context.app_items[APP_CALCULATOR].button_icon);
    lv_img_set_src(home_context.app_items[APP_CALCULATOR].button_icon_img,
                   &ui_img_icon_calculator);
    lv_obj_center(home_context.app_items[APP_CALCULATOR].button_icon_img);
#endif
    home_context.app_items[APP_CALCULATOR].button_label = lv_label_create(
        home_context.app_items[APP_CALCULATOR].button);
    lv_obj_set_style_text_font(home_context.app_items[APP_CALCULATOR].button_label,
                               &ui_font_chinese_24_4, 0);

    home_context.app_items[APP_PC_MONITOR].button = lv_btn_create(home_context.app_launcher);
    lv_obj_add_style(home_context.app_items[APP_PC_MONITOR].button,
                     &home_context.style_btn_normal, 0);
    home_context.app_items[APP_PC_MONITOR].button_icon = lv_obj_create(
        home_context.app_items[APP_PC_MONITOR].button);
    lv_obj_set_style_pad_all(home_context.app_items[APP_PC_MONITOR].button_icon, 0, 0);
#ifdef APP_USE_TEXT
    home_context.app_items[APP_PC_MONITOR].button_icon_label = lv_label_create(
        home_context.app_items[APP_PC_MONITOR].button_icon);
    lv_obj_set_style_text_font(home_context.app_items[APP_PC_MONITOR].button_icon_label,
                               &ui_font_chinese_24_4, 0);
    lv_obj_center(home_context.app_items[APP_PC_MONITOR].button_icon_label);
#else
    home_context.app_items[APP_PC_MONITOR].button_icon_img = lv_img_create(
        home_context.app_items[APP_PC_MONITOR].button_icon);
    lv_img_set_src(home_context.app_items[APP_PC_MONITOR].button_icon_img,
                   &ui_img_icon_monitor);
    lv_obj_center(home_context.app_items[APP_PC_MONITOR].button_icon_img);
#endif
    home_context.app_items[APP_PC_MONITOR].button_label = lv_label_create(
        home_context.app_items[APP_PC_MONITOR].button);
    lv_obj_set_style_text_font(home_context.app_items[APP_PC_MONITOR].button_label,
                               &ui_font_chinese_24_4, 0);

    home_context.app_items[APP_CLOCK].button = lv_btn_create(home_context.app_launcher);
    lv_obj_add_style(home_context.app_items[APP_CLOCK].button,
                     &home_context.style_btn_normal, 0);
    home_context.app_items[APP_CLOCK].button_icon = lv_obj_create(
        home_context.app_items[APP_CLOCK].button);
    lv_obj_set_style_pad_all(home_context.app_items[APP_CLOCK].button_icon, 0, 0);
#ifdef APP_USE_TEXT
    home_context.app_items[APP_CLOCK].button_icon_label = lv_label_create(
        home_context.app_items[APP_CLOCK].button_icon);
    lv_obj_set_style_text_font(home_context.app_items[APP_CLOCK].button_icon_label,
                               &ui_font_chinese_24_4, 0);
    lv_obj_center(home_context.app_items[APP_CLOCK].button_icon_label);
#else
    home_context.app_items[APP_CLOCK].button_icon_img = lv_img_create(
        home_context.app_items[APP_CLOCK].button_icon);
    lv_img_set_src(home_context.app_items[APP_CLOCK].button_icon_img,
                   &ui_img_icon_time);
    lv_obj_center(home_context.app_items[APP_CLOCK].button_icon_img);
#endif
    home_context.app_items[APP_CLOCK].button_label = lv_label_create(
        home_context.app_items[APP_CLOCK].button);
    lv_obj_set_style_text_font(home_context.app_items[APP_CLOCK].button_label,
                               &ui_font_chinese_24_4, 0);

    ui_home_app_item_t *shortcut = &home_context.app_items[APP_SHORTCUT_CONSOLE];
    shortcut->button = lv_btn_create(home_context.app_launcher);
    shortcut->button_icon = lv_obj_create(shortcut->button);
    lv_obj_set_style_pad_all(shortcut->button_icon, 0, 0);
#ifdef APP_USE_TEXT
    shortcut->button_icon_label = lv_label_create(shortcut->button_icon);
    lv_obj_set_style_text_font(shortcut->button_icon_label, &ui_font_chinese_24_4, 0);
    lv_obj_center(shortcut->button_icon_label);
#else
    shortcut->button_icon_img = lv_img_create(shortcut->button_icon);
    lv_obj_center(shortcut->button_icon_img);
#endif
    shortcut->button_label = lv_label_create(shortcut->button);
    lv_obj_set_style_text_font(shortcut->button_label, &ui_font_chinese_24_4, 0);

    /*
     * 在所有对象创建完成后统一应用网格位置和状态样式。
     * 这样新增应用时只需补充描述表和对象，不会遗漏文字颜色、按下反馈或禁用状态。
     */
    for (uint32_t app_id = 0; app_id < APP_COUNT; app_id++)
    {
        ui_home_app_item_t *item = &home_context.app_items[app_id];
        const ui_home_app_descriptor_t *descriptor = &app_descriptors[app_id];

        /* 外层网格对象只负责布局，清除点击能力，避免用户点到图标外部时误打开应用。 */
        lv_obj_remove_style_all(item->button);
        lv_obj_add_style(item->button, &home_context.style_btn_normal, 0);
        lv_obj_clear_flag(item->button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_event_cb(item->button, ui_home_app_click_event_cb);
        lv_obj_set_grid_cell(item->button,
                             LV_GRID_ALIGN_STRETCH, descriptor->grid_column, 1,
                             LV_GRID_ALIGN_STRETCH, descriptor->grid_row, 1);

        /* 白色圆角小框既是图标背景，也是该应用唯一的触摸热区。 */
        lv_obj_set_size(item->button_icon, 72, 72);
        // 图标底座只用于点击，禁止弹性滚动及滚动条，避免误拖后出现细竖条。
        lv_obj_clear_flag(item->button_icon, LV_OBJ_FLAG_EVENT_BUBBLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scrollbar_mode(item->button_icon, LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_style_bg_color(item->button_icon, lv_color_hex(HOME_UI_CARD_COLOR), 0);
        lv_obj_set_style_bg_opa(item->button_icon, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(item->button_icon, 1, 0);
        lv_obj_set_style_border_color(item->button_icon,
                                      lv_color_hex(HOME_UI_BORDER_COLOR), 0);
        lv_obj_set_style_radius(item->button_icon, 16, 0);
        lv_obj_set_style_shadow_width(item->button_icon, 6, 0);
        lv_obj_set_style_shadow_opa(item->button_icon, LV_OPA_10, 0);
        lv_obj_add_style(item->button_icon,
                         &home_context.style_btn_pressed, LV_STATE_PRESSED);
        lv_obj_add_style(item->button_icon,
                         &home_context.style_btn_disabled, LV_STATE_DISABLED);

        lv_label_set_text(item->button_label, descriptor->name);
        lv_obj_set_width(item->button_label, lv_pct(100));
        lv_obj_clear_flag(item->button_label, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_text_align(item->button_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(item->button_label,
                                    lv_color_hex(descriptor->enabled
                                                     ? HOME_UI_TEXT_COLOR
                                                     : HOME_UI_DISABLED_TEXT),
                                    0);

#ifdef APP_USE_TEXT
        lv_label_set_text(item->button_icon_label, descriptor->fallback_icon);
        lv_obj_set_style_text_color(item->button_icon_label,
                                    lv_color_hex(descriptor->enabled
                                                     ? 0x2563A6
                                                     : HOME_UI_DISABLED_TEXT),
                                    0);
#else
        if (descriptor->icon != NULL)
        {
            lv_img_set_src(item->button_icon_img, descriptor->icon);
            lv_obj_set_style_img_opa(item->button_icon_img,
                                     descriptor->enabled ? LV_OPA_COVER : LV_OPA_50,
                                     0);
        }
        else
        {
            lv_label_set_text(item->button_icon_label, descriptor->fallback_icon);
            lv_obj_set_style_text_color(item->button_icon_label,
                                        lv_color_hex(HOME_UI_PRIMARY_BLUE), 0);
        }
#endif

        if (!descriptor->enabled)
        {
            lv_obj_clear_flag(item->button_icon, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_state(item->button_icon, LV_STATE_DISABLED);
        }
        else
        {
            lv_obj_add_flag(item->button_icon, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(item->button_icon,
                                ui_home_app_click_event_cb,
                                LV_EVENT_CLICKED,
                                NULL);
        }
    }
}

static void ui_home_app_click_event_cb(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t *target = lv_event_get_target(event);

    if (code != LV_EVENT_CLICKED)
    {
        return;
    }

    if (target == home_context.app_items[APP_UART_TERMINAL].button_icon) // 打开串口调试助手
    {
        ui_uart_terminal_create(lv_scr_act());
    }
    else if (target == home_context.app_items[APP_FILE_MANAGER].button_icon)
    {
        ui_file_manager_create(lv_scr_act());
    }
    else if (target == home_context.app_items[APP_SETTINGS].button_icon)
    {
        ui_settings_create(lv_scr_act());
    }
    else if (target == home_context.app_items[APP_DAPLINK].button_icon)
    {
        ui_daplink_create(lv_scr_act());
    }
    else if (target == home_context.app_items[APP_WEATHER].button_icon)
    {
        ui_weather_create(lv_scr_act());
    }
    else if (target == home_context.app_items[APP_MUSIC].button_icon)
    {
        ui_music_create(lv_scr_act());
    }
    else if (target == home_context.app_items[APP_CALENDAR].button_icon) // 打开日历
    {
        ui_calendar_create(lv_scr_act());
    }
    else if (target == home_context.app_items[APP_CALCULATOR].button_icon)
    {
        ui_calculator_create(lv_scr_act());
    }
    else if (target == home_context.app_items[APP_CLOCK].button_icon)
    {
        ui_clock_create(lv_scr_act());
    }
    else if (target == home_context.app_items[APP_SHORTCUT_CONSOLE].button_icon)
    {
        ui_shortcut_console_create(lv_scr_act());
    }
    else if (target == home_context.app_items[APP_PC_MONITOR].button_icon)
    {
        ui_pc_monitor_create(lv_scr_act());
    }
}

static void ui_home_update_system_monitor(void)
{
    const system_monitor_snapshot_t *snapshot;

    system_monitor_sample(lv_tick_get());
    snapshot = system_monitor_get_snapshot();
    if (!snapshot->valid)
    {
        return;
    }

    lv_label_set_text_fmt(home_context.status_bar_cpu_usage_label,
                          "CPU:%u%%", snapshot->cpu_usage_percent);
    lv_label_set_text_fmt(home_context.status_bar_ram_usage_label,
                          "RAM:%u%%", snapshot->ram_usage_percent);
    lv_label_set_text_fmt(home_context.status_bar_fps_label,
                          "FPS:%u", snapshot->fps);
}

// 定时调度入口，定时器1s
static void ui_home_refresh_timer_cb(lv_timer_t* t)
{
    ui_home_refresh_wallpaper();
    LV_UNUSED(t);
    ui_home_update_system_monitor();
    ui_home_update_wifi_icon();
    static uint32_t last_time_year   = 0xFF;  // 年
    static uint8_t  last_time_month  = 0xFF;  // 月
    static uint8_t  last_time_day    = 0xFF;  // 日
    static uint8_t  last_time_hour   = 0xFF;  // 时
    static uint8_t  last_time_minute = 0xFF;  // 分
    time_service_datetime_t datetime = {0};

    if (time_service_get_datetime(&datetime)) // 从RTC读取日期和时间
    {
        // 如果分钟/小时更新了，则刷新重绘到屏幕上
        if ((datetime.minute != last_time_minute) || (datetime.hour != last_time_hour))
        {
            // 把读取到的RTC时间，刷新显示到主界面
            char time_str[6];   // 用于存储时间，例如: "23:09"
            ui_home_format_time(time_str, datetime.hour, datetime.minute); // 格式化时间
            time_str[5] = '\0'; // 手动补上结束符
            lv_label_set_text(home_context.status_bar_time_label, time_str);
            lv_label_set_text(home_context.tw_time_label, time_str);
            last_time_minute = datetime.minute;
            last_time_hour = datetime.hour;
            if ((datetime.day != last_time_day) ||
                (datetime.month != last_time_month) ||
                (datetime.year != last_time_year))
            {
                char date_str[32]; // 用于存储日期，例如："9月22日 周二"
                ui_home_format_date(date_str, datetime.month, datetime.day, datetime.weekday); // 格式化日期
                lv_label_set_text(home_context.tw_date_label, date_str);
                last_time_day = datetime.day;
                last_time_month = datetime.month;
                last_time_year = datetime.year;
            }

            // 向队列发送命令，0点0分请求同步SNTP时间
            if ((datetime.hour == 0) && (datetime.minute == 0))
            {
                if (wifi_service_enqueue_command(WIFI_SERVICE_CMD_GET_SNTPTIME) == false)
                {
                    // printf("队列发送失败\r\n");
                    // 队列繁忙，下一个周期重新请求
                }
            }
        }
    }

    static uint32_t weather_version = UINT32_MAX;
    const weather_snapshot_t *weather = weather_service_get_snapshot();
    if (weather_version != weather->version)
    {
        weather_version = weather->version;
        if (weather->current_valid)
        {
            lv_label_set_text_fmt(home_context.tw_temperature_label, "%d",
                                  weather->current.temperature);
            lv_label_set_text(home_context.tw_weather_text_label, weather->current.text);
            ui_home_set_weather_icon(weather->current.code);
        }
        else
        {
            // 切换城市或清空配置后立即移除旧天气，不把旧数据当作新城市结果。
            lv_label_set_text(home_context.tw_temperature_label, "--");
            lv_label_set_text(home_context.tw_weather_text_label, "待更新");
            ui_home_set_weather_icon(99);
        }
    }

}

// 格式化日期，例如: "9月16日 周三"
static void ui_home_format_date(char* out, uint8_t month, uint8_t date, uint8_t weekday)
{
    const char* week_str[] = {"禁止", "周一", "周二", "周三", "周四", "周五", "周六", "周日"}; // weekday: 1~7对应周一至周日
    sprintf(out, "%d月%d日 %s", month, date, week_str[weekday]);
}

// 格式化时间，例如: "23:09"
static void ui_home_format_time(char* out, uint8_t hour, uint8_t minute)
{
    sprintf(out, "%02d:%02d", hour, minute);
}

void ui_home_refresh_wallpaper(void)
{
    if (home_context.root_obj == NULL) return;
    wallpaper_snapshot_t snapshot;
    wallpaper_service_get_snapshot(&snapshot);
    if (home_context.wallpaper_ready && home_context.wallpaper_version == snapshot.version) return;
    home_context.wallpaper_ready = true;
    home_context.wallpaper_version = snapshot.version;
    const lv_img_dsc_t *image = ui_wallpaper_image(snapshot.builtin_id, false);
    // 原图作为根对象背景，不参与网格布局，也不改变图标的点击范围。
    lv_obj_set_style_bg_img_src(home_context.root_obj, image, 0);
    lv_obj_set_style_bg_img_opa(home_context.root_obj, image ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    // 静态半透明卡片提高壁纸上的对比度，不改变布局，也不处理天气图标像素。
    bool tinted = image != NULL;
    lv_obj_set_style_bg_color(home_context.datetime_weather, lv_color_hex(UI_HOME_TINT_COLOR), 0);
    lv_obj_set_style_bg_opa(home_context.datetime_weather, tinted ? UI_HOME_TINT_OPACITY : LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(home_context.datetime_weather, tinted ? 12 : 0, 0);
    lv_obj_set_style_shadow_width(home_context.datetime_weather, 0, 0);
    lv_color_t primary = tinted ? lv_color_white() : lv_color_hex(HOME_UI_PRIMARY_BLUE);
    lv_color_t secondary = lv_color_hex(tinted ? 0xE6EDF5 : HOME_UI_MUTED_COLOR);
    lv_obj_set_style_text_color(home_context.tw_time_label, primary, 0);
    lv_obj_set_style_text_color(home_context.tw_temperature_label, primary, 0);
    lv_obj_set_style_text_color(home_context.tw_temperature_unit, primary, 0);
    lv_obj_set_style_text_color(home_context.tw_date_label, secondary, 0);
    lv_obj_set_style_text_color(home_context.tw_weather_text_label, secondary, 0);
    lv_obj_set_style_bg_color(home_context.datetime_divider,
        tinted ? lv_color_white() : lv_color_hex(HOME_UI_BORDER_COLOR), 0);
    lv_obj_set_style_bg_opa(home_context.datetime_divider, tinted ? (lv_opa_t)64 : LV_OPA_COVER, 0);
    // 由状态栏模块保留 App 的浅色底衬，并同步主页/App 的文字颜色。
    ui_status_bar_set_home_wallpaper(tinted);
    lv_obj_set_style_bg_opa(home_context.system_status_bar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(home_context.system_status_bar, 0, 0);
    for (unsigned i = 0; i < APP_COUNT; i++)
    {
        lv_obj_t *label = home_context.app_items[i].button_label;
        lv_obj_set_style_bg_opa(label, LV_OPA_TRANSP, 0);
    }
}

static lv_obj_t *ui_home_create_root(lv_obj_t *parent)
{
    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root, lv_color_hex(HOME_UI_BG_COLOR), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_radius(root, 0, 0);
    lv_obj_set_style_pad_all(root, 8, 0);
    lv_obj_set_style_pad_gap(root, 8, 0);
    return root;
}

static void ui_home_configure_layout(void)
{
    static const lv_coord_t main_grid_cols[] = { LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST };
    static const lv_coord_t main_grid_rows[] = {
        42, 136, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
    };
    lv_obj_set_grid_dsc_array(home_context.root_obj, main_grid_cols, main_grid_rows);
    lv_obj_set_grid_cell(home_context.system_status_bar, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_set_grid_cell(home_context.datetime_weather, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_grid_cell(home_context.app_launcher, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
}

void ui_home_create(lv_obj_t* parent)
{
    system_monitor_init();
    home_context.refresh_timer = lv_timer_create(ui_home_refresh_timer_cb, 1000, NULL); // 创建定时器，周期1秒
    home_context.root_obj = ui_home_create_root(parent);
    ui_home_create_status_bar(home_context.root_obj);              // 创建状态栏
    ui_home_create_datetime_weather_panel(home_context.root_obj);  // 创建时间和天气面板
    ui_home_create_app_launcher(home_context.root_obj);            // 创建应用启动器
    ui_home_configure_layout(); // 配置整体布局
    ui_home_refresh_wallpaper();
}

