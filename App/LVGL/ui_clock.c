#include "ui_clock.h"
#include "ui_status_bar.h"
#include "ui_fonts.h"
#include "wifi_service_port.h"
#include "environment_service.h"
#include <string.h>

#define CLOCK_COLOR_BG      0x121417U
#define CLOCK_COLOR_TEXT    0xF2F4F7U
#define CLOCK_COLOR_MUTED   0xAAB4C2U
#define CLOCK_COLOR_BORDER  0x303640U
#define CLOCK_COLOR_BLUE    0x64B5F6U

typedef struct
{
    lv_obj_t *root;
    lv_obj_t *time_label;          // 时分和秒分别固定宽度，避免时间变化时跳动。
    lv_obj_t *seconds_label;
    lv_obj_t *date_label;
    lv_obj_t *weekday_label;
    lv_obj_t *temperature_label;
    lv_obj_t *humidity_label;
    lv_obj_t *status_label;
    lv_obj_t *week_cells[7];       // 周一到周日共七格，RTC 无效时取消高亮。
    lv_obj_t *week_marks[7];
    lv_timer_t *timer;
    time_service_datetime_t datetime;
    bool time_valid;
} ui_clock_context_t;

static ui_clock_context_t clock_context;

static void clock_update_week(unsigned weekday)
{
    for (unsigned i = 0; i < 7U; i++)
    {
        bool today = weekday == i + 1U;
        bool passed = weekday > i + 1U;
        lv_obj_set_style_bg_color(clock_context.week_cells[i],
            today ? lv_palette_main(LV_PALETTE_GREEN) : lv_color_hex(passed ? 0x20382B : 0x272C33), 0);
        lv_obj_set_style_text_color(clock_context.week_cells[i],
            lv_color_hex(today ? 0xFFFFFF : passed ? 0xB0CDBA : 0xAAB4C2), 0);
        if (today) lv_obj_clear_flag(clock_context.week_marks[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(clock_context.week_marks[i], LV_OBJ_FLAG_HIDDEN);
    }
}

// 相同文字不重复设置，避免 250ms 检查触发无意义重绘和内存分配。
static void clock_set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0)
        lv_label_set_text(label, text);
}

static bool clock_datetime_valid(const time_service_datetime_t *date)
{
    static const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (date->year < 2000U || date->year > 2099U || date->month < 1U || date->month > 12U ||
        date->weekday < 1U || date->weekday > 7U || date->hour > 23U ||
        date->minute > 59U || date->second > 59U) return false;
    unsigned limit = days[date->month - 1U];
    if (date->month == 2U && date->year % 4U == 0U) limit++;
    return date->day >= 1U && date->day <= limit;
}

static void clock_update_time(void)
{
    static const char *weekdays[] = {"星期一", "星期二", "星期三", "星期四", "星期五", "星期六", "星期日"};
    time_service_datetime_t now = {0};
    bool initialized = time_service_is_initialized();
    bool readable = initialized && time_service_get_datetime(&now);
    bool valid = readable && clock_datetime_valid(&now);
    if (!valid)
    {
        clock_set_text(clock_context.time_label, "--:--");
        // 用户的 48px 字体只有数字和冒号；未校时时不显示缺字方框。
        clock_set_text(clock_context.seconds_label, "");
        lv_obj_set_style_text_font(clock_context.date_label, &ui_font_chinese_24_4, 0);
        clock_set_text(clock_context.date_label, !initialized ? "时间未同步" :
                       !readable ? "时间读取失败" : "时间数据无效");
        clock_set_text(clock_context.weekday_label, "");
        if (clock_context.time_valid) clock_update_week(0);
        clock_context.time_valid = false;
        return;
    }

    char text[48];
    if (!clock_context.time_valid || now.hour != clock_context.datetime.hour || now.minute != clock_context.datetime.minute)
    {
        lv_snprintf(text, sizeof(text), "%02u:%02u", now.hour, now.minute);
        clock_set_text(clock_context.time_label, text);
    }
    if (!clock_context.time_valid || now.second != clock_context.datetime.second)
    {
        lv_snprintf(text, sizeof(text), "%02u", now.second);
        clock_set_text(clock_context.seconds_label, text);
    }
    if (!clock_context.time_valid || now.year != clock_context.datetime.year ||
        now.month != clock_context.datetime.month || now.day != clock_context.datetime.day ||
        now.weekday != clock_context.datetime.weekday)
    {
        lv_obj_set_style_text_font(clock_context.date_label, &ui_font_chinese_48_4, 0);
        lv_snprintf(text, sizeof(text), "%02u月%02u日", now.month, now.day);
        clock_set_text(clock_context.date_label, text);
        clock_set_text(clock_context.weekday_label, weekdays[now.weekday - 1U]);
        clock_update_week(now.weekday);
    }
    clock_context.datetime = now;
    clock_context.time_valid = true;
}

static void clock_update_environment(void)
{
    environment_snapshot_t snapshot;
    environment_service_get_snapshot(&snapshot);
    if (snapshot.valid)
    {
        char text[24];
        int value = snapshot.temperature_x10;
        unsigned magnitude = value < 0 ? (unsigned)-value : (unsigned)value;
        // 分离符号，正确显示 -0.5℃，不会因整数除法丢失负号。
        lv_snprintf(text, sizeof(text), "%s%u.%u", value < 0 ? "-" : "", magnitude / 10U, magnitude % 10U);
        clock_set_text(clock_context.temperature_label, text);
        lv_snprintf(text, sizeof(text), "%u.%u", snapshot.humidity_x10 / 10U, snapshot.humidity_x10 % 10U);
        clock_set_text(clock_context.humidity_label, text);
    }
    else
    {
        clock_set_text(clock_context.temperature_label, "--.-");
        clock_set_text(clock_context.humidity_label, "--.-");
    }

    const char *status;
    switch (snapshot.status)
    {
    case ENVIRONMENT_OK: status = "室内环境"; break;
    case ENVIRONMENT_NOT_CONNECTED: status = "SHT30 未连接"; break;
    case ENVIRONMENT_READ_ERROR: status = "SHT30 读取失败"; break;
    case ENVIRONMENT_CRC_ERROR: status = "SHT30 校验失败"; break;
    case ENVIRONMENT_STALE: status = "SHT30 数据已过期"; break;
    default: status = "等待环境数据"; break;
    }
    clock_set_text(clock_context.status_label, status);
}

static void clock_refresh_cb(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    clock_update_time();
    clock_update_environment();
}

static void clock_deleted_cb(lv_event_t *event)
{
    LV_UNUSED(event);
    // 页面拥有定时器，必须先删除回调，再清空控件指针。
    if (clock_context.timer != NULL) lv_timer_del(clock_context.timer);
    memset(&clock_context, 0, sizeof(clock_context));
}

static void clock_home_clicked(lv_event_t *event)
{
    LV_UNUSED(event);
    lv_obj_del(clock_context.root);
}

static lv_obj_t *clock_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(label, text);
    return label;
}

static lv_obj_t *clock_card(lv_obj_t *parent)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x1C2026), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(CLOCK_COLOR_BORDER), 0);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

static lv_obj_t *clock_create_environment_card(lv_obj_t *parent, const char *title, const char *unit, uint32_t color)
{
    lv_obj_t *card = clock_card(parent);
    lv_obj_set_style_bg_color(card, lv_color_hex(color == CLOCK_COLOR_BLUE ? 0x192735 : 0x172B29), 0);
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_height(card, lv_pct(100));
    lv_obj_t *label = clock_label(card, title, &ui_font_chinese_24_4, CLOCK_COLOR_MUTED);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 20, 12);
    // 固定宽度容纳 48px 的负温度与 100.0，数值变化不会推动单位。
    lv_obj_t *value = clock_label(card, "--.-", &ui_font_chinese_48_4, color);
    lv_obj_set_width(value, 140);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(value, LV_ALIGN_BOTTOM_MID, -20, -12);
    label = clock_label(card, unit, &ui_font_chinese_24_4, color);
    // 单位与大号数值按字体基线对齐。
    lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 74, -12 +
        ui_font_chinese_24_4.base_line - ui_font_chinese_48_4.base_line);
    return value;
}

static void clock_create_week_progress(lv_obj_t *parent)
{
    static const char *names[] = {"一", "二", "三", "四", "五", "六", "日"};
    lv_obj_t *panel = clock_card(parent);
    lv_obj_set_grid_cell(panel, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 2);
    lv_obj_set_style_pad_hor(panel, 3, 0);
    lv_obj_set_style_pad_ver(panel, 8, 0);
    lv_obj_set_style_pad_row(panel, 4, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    for (unsigned i = 0; i < 7U; i++)
    {
        lv_obj_t *cell = lv_obj_create(panel);
        lv_obj_remove_style_all(cell);
        lv_obj_set_width(cell, lv_pct(100));
        lv_obj_set_height(cell, 0);
        lv_obj_set_flex_grow(cell, 1);
        lv_obj_set_style_radius(cell, 6, 0);
        lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, 0);
        lv_obj_set_style_text_font(cell, &ui_font_chinese_24_4, 0);
        lv_obj_clear_flag(cell, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *text = lv_label_create(cell);
        lv_label_set_text(text, names[i]);
        lv_obj_center(text);
        lv_obj_t *mark = lv_obj_create(cell);
        lv_obj_remove_style_all(mark);
        lv_obj_set_size(mark, 3, 16);
        lv_obj_set_style_bg_color(mark, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(mark, LV_OPA_COVER, 0);
        lv_obj_align(mark, LV_ALIGN_LEFT_MID, 1, 0);
        clock_context.week_cells[i] = cell;
        clock_context.week_marks[i] = mark;
    }
    // 首次打开先清除进度，取得有效 RTC 后再突出今天。
    clock_update_week(0);
}

void ui_clock_create(lv_obj_t *parent)
{
    if (clock_context.root != NULL)
    {
        lv_obj_move_foreground(clock_context.root);
        return;
    }

    lv_obj_t *root = lv_obj_create(parent);
    clock_context.root = root;
    lv_obj_remove_style_all(root);
    lv_obj_set_style_bg_color(root, lv_color_hex(CLOCK_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(root, 12, 0);
    lv_obj_set_style_pad_row(root, 12, 0);
    lv_obj_set_style_pad_column(root, 12, 0);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(root, clock_deleted_cb, LV_EVENT_DELETE, NULL);
    ui_status_bar_attach_app(root);

    // 网格只负责四个区域，时间与环境数值在各自卡片内固定对齐。
    static const lv_coord_t columns[] = {LV_GRID_FR(1), 48, LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t rows[] = {42, LV_GRID_FR(1), 112, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(root, columns, rows);
    lv_obj_t *header = lv_obj_create(root);
    lv_obj_remove_style_all(header);
    lv_obj_set_grid_cell(header, LV_GRID_ALIGN_STRETCH, 0, 2, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *label = lv_label_create(header);
    lv_obj_set_style_text_font(label, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(label, lv_palette_main(LV_PALETTE_PINK), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text_static(label, "时间");
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_t *home = lv_btn_create(header);
    lv_obj_remove_style_all(home);
    lv_obj_set_size(home, 112, 38);
    lv_obj_align(home, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(home, lv_color_hex(0x262C34), 0);
    lv_obj_set_style_bg_opa(home, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(home, 6, 0);
    lv_obj_set_style_border_width(home, 1, 0);
    lv_obj_set_style_border_color(home, lv_color_hex(CLOCK_COLOR_BORDER), 0);
    lv_obj_set_style_bg_color(home, lv_color_hex(0xF44336), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(home, lv_color_hex(CLOCK_COLOR_TEXT), 0);
    lv_obj_set_style_text_color(home, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_set_style_text_font(home, &ui_font_chinese_24_4, 0);
    label = lv_label_create(home);
    lv_label_set_text(label, "返回主页");
    lv_obj_center(label);
    lv_obj_add_event_cb(home, clock_home_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *card = clock_card(root);
    lv_obj_set_grid_cell(card, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    clock_context.time_label = clock_label(card, "--:--", &ui_font_chinese_144_4, CLOCK_COLOR_BLUE);
    lv_obj_set_size(clock_context.time_label, 410, ui_font_chinese_144_4.line_height);
    lv_obj_align(clock_context.time_label, LV_ALIGN_LEFT_MID, 0, 0);
    clock_context.date_label = clock_label(card, "", &ui_font_chinese_48_4, CLOCK_COLOR_TEXT);
    // 日期与星期整体居中，两行共享左缘并保留均匀留白。
    lv_obj_align(clock_context.date_label, LV_ALIGN_TOP_LEFT, 480, 60);
    clock_context.weekday_label = clock_label(card, "", &ui_font_chinese_48_4, 0xB6BEC9);
    lv_obj_align(clock_context.weekday_label, LV_ALIGN_TOP_LEFT, 480, 126);
    // 秒数固定在分钟右下侧，与日期组错开，避免数字变化推动其他控件。
    clock_context.seconds_label = clock_label(card, "", &ui_font_chinese_48_4, CLOCK_COLOR_BLUE);
    lv_obj_set_width(clock_context.seconds_label, 62);
    lv_obj_set_style_text_align(clock_context.seconds_label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(clock_context.seconds_label, LV_ALIGN_TOP_LEFT, 364, 0);

    lv_obj_t *environment_row = lv_obj_create(root);
    lv_obj_remove_style_all(environment_row);
    lv_obj_set_grid_cell(environment_row, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
    lv_obj_set_flex_flow(environment_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(environment_row, 12, 0);
    clock_context.temperature_label = clock_create_environment_card(environment_row, "温度", "℃", CLOCK_COLOR_BLUE);
    clock_context.humidity_label = clock_create_environment_card(environment_row, "相对湿度", "%", 0x5DD6BE);
    clock_context.status_label = clock_label(header, "", &ui_font_chinese_24_4, CLOCK_COLOR_MUTED);
    lv_obj_align(clock_context.status_label, LV_ALIGN_LEFT_MID, 80, 0);
    clock_create_week_progress(root);
    // 先完成网格布局，再用两种字体的基线计算秒数位置，避免字号变化后底部错位。
    lv_obj_update_layout(root);
    lv_font_glyph_dsc_t large_digit;
    lv_font_glyph_dsc_t small_digit;
    lv_font_get_glyph_dsc(&ui_font_chinese_144_4, &large_digit, '0', 0);
    lv_font_get_glyph_dsc(&ui_font_chinese_48_4, &small_digit, '0', 0);
    // 字形在基线下的伸出量也要计入，确保数字可见底边对齐。
    lv_obj_set_y(clock_context.seconds_label, lv_obj_get_y(clock_context.time_label) +
        ui_font_chinese_144_4.line_height - ui_font_chinese_144_4.base_line -
        ui_font_chinese_48_4.line_height + ui_font_chinese_48_4.base_line +
        small_digit.ofs_y - large_digit.ofs_y);
    clock_refresh_cb(NULL);
    clock_context.timer = lv_timer_create(clock_refresh_cb, 250, NULL);
}
