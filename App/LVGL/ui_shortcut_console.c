#include "ui_shortcut_console.h"

#include "shortcut_service.h"
#include "ui_fonts.h"
#include "ui_status_bar.h"

#define SHORTCUT_COLOR_MUTED 0xB8B8BE
#define SHORTCUT_COLOR_READY 0x66BB6A

static const struct
{
    const char *name;
    const char *key;
    const char *icon;
} shortcut_labels[SHORTCUT_ACTION_COUNT] =
{
    [SHORTCUT_RUN]          = {"运行", "F5", LV_SYMBOL_PLAY},
    [SHORTCUT_DEBUG]        = {"调试", "Ctrl+F5", LV_SYMBOL_SETTINGS},
    [SHORTCUT_BUILD]        = {"编译", "F7", LV_SYMBOL_OK},
    [SHORTCUT_DOWNLOAD]     = {"下载", "F8", LV_SYMBOL_DOWNLOAD},
    [SHORTCUT_LOCK]         = {"锁屏", "Win+L", "\xEF\x80\xA3"},
    [SHORTCUT_CLIPBOARD]    = {"剪贴板历史", "Win+V", LV_SYMBOL_COPY},
    [SHORTCUT_TASK_MANAGER] = {"任务管理器", "Ctrl+Shift+Esc", LV_SYMBOL_LIST},
    [SHORTCUT_SHOW_DESKTOP] = {"显示桌面", "Win+D", LV_SYMBOL_HOME},
    [SHORTCUT_PLAY_PAUSE]   = {"播放/暂停", NULL, LV_SYMBOL_PLAY},
    [SHORTCUT_MUTE]         = {"静音切换", NULL, LV_SYMBOL_MUTE},
    [SHORTCUT_VOLUME_DOWN]  = {"音量 -", NULL, LV_SYMBOL_VOLUME_MID},
    [SHORTCUT_VOLUME_UP]    = {"音量 +", NULL, LV_SYMBOL_VOLUME_MAX}
};

static lv_obj_t *page;
static lv_obj_t *usb_status;
static lv_obj_t *usb_ready_dot;
static lv_obj_t *buttons[SHORTCUT_ACTION_COUNT];
static lv_timer_t *status_timer;
static uint32_t busy_tick;
static bool busy_feedback;
static bool usb_ready;

static lv_obj_t *create_label(lv_obj_t *parent, const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text_static(label, text);
    return label;
}

static void refresh_status(lv_timer_t *timer)
{
    (void)timer;
    bool ready = shortcut_service_ready();
    if (ready != usb_ready)
    {
        usb_ready = ready;
        for (unsigned int i = 0; i < SHORTCUT_ACTION_COUNT; i++)
        {
            if (ready)
            {
                lv_obj_clear_state(buttons[i], LV_STATE_DISABLED);
            }
            else
            {
                lv_obj_add_state(buttons[i], LV_STATE_DISABLED);
            }
        }
    }

    if (busy_feedback && (!ready || lv_tick_elaps(busy_tick) >= 1000U))
    {
        busy_feedback = false;
    }
    const char *text = ready ? (busy_feedback ? "USB 发送忙" : "USB 已就绪") : "USB 未连接";
    if (lv_label_get_text(usb_status) != text)
    {
        const bool show_ready = ready && !busy_feedback;
        lv_label_set_text_static(usb_status, text);
        lv_obj_set_style_text_color(usb_status,
                                    lv_color_hex(show_ready ? SHORTCUT_COLOR_READY : SHORTCUT_COLOR_MUTED), 0);
        if (show_ready)
        {
            lv_obj_clear_flag(usb_ready_dot, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(usb_ready_dot, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void shortcut_triggered(lv_event_t *event)
{
    if (lv_obj_has_state(lv_event_get_current_target(event), LV_STATE_DISABLED))
    {
        return;
    }

    // USB 发送异步完成，触摸回调只提交动作。
    const shortcut_action_t *action = lv_event_get_user_data(event);
    if (shortcut_service_send(*action) == SHORTCUT_BUSY)
    {
        busy_tick = lv_tick_get();
        busy_feedback = true;
    }
    refresh_status(NULL);
}

static void close_clicked(lv_event_t *event)
{
    (void)event;
    lv_obj_del(page);
}

static void page_deleted(lv_event_t *event)
{
    if (lv_event_get_target(event) == page)
    {
        shortcut_service_cancel_pending();
        lv_timer_del(status_timer);
        page = NULL;
    }
}

static lv_obj_t *create_button(lv_obj_t *parent, uint32_t pressed_color)
{
    lv_obj_t *button = lv_btn_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x38373C), 0);
    lv_obj_set_style_text_color(button, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(0x56555A), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed_color), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(button, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x343338), LV_STATE_DISABLED);
    lv_obj_set_style_text_color(button, lv_color_hex(0x96969F), LV_STATE_DISABLED);
    return button;
}

void ui_shortcut_console_create(lv_obj_t *parent)
{
    if (page != NULL)
    {
        lv_obj_move_foreground(page);
        return;
    }

    static const lv_coord_t columns[] =
    {
        64, LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
    };
    static const lv_coord_t rows[] =
    {
        42, LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST
    };
    static const struct
    {
        const char *title;
        uint32_t color;
    } groups[] =
    {
        {"开发", 0x64B5F6},
        {"桌面", 0xBA9BFA},
        {"媒体", 0x4DB6AC}
    };
    static shortcut_action_t actions[SHORTCUT_ACTION_COUNT];

    page = lv_obj_create(parent);
    lv_obj_remove_style_all(page);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(page, lv_color_hex(0x121417), 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(page, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_pad_all(page, 12, 0);
    lv_obj_set_style_pad_column(page, 10, 0);
    lv_obj_set_style_pad_row(page, 15, 0);
    lv_obj_set_grid_dsc_array(page, columns, rows);
    ui_status_bar_attach_app(page);

    lv_obj_t *header = lv_obj_create(page);
    lv_obj_remove_style_all(header);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_grid_cell(header, LV_GRID_ALIGN_STRETCH, 0, 5, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *title = create_label(header, "快捷键");
    lv_obj_set_style_text_color(title, lv_palette_main(LV_PALETTE_PINK), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 10, 0);
    usb_ready_dot = lv_obj_create(header);
    lv_obj_remove_style_all(usb_ready_dot);
    lv_obj_clear_flag(usb_ready_dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(usb_ready_dot, 8, 8);
    lv_obj_set_style_radius(usb_ready_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(usb_ready_dot, lv_color_hex(SHORTCUT_COLOR_READY), 0);
    lv_obj_set_style_bg_opa(usb_ready_dot, LV_OPA_COVER, 0);
    lv_obj_align_to(usb_ready_dot, title, LV_ALIGN_OUT_RIGHT_MID, 20, 0);
    lv_obj_add_flag(usb_ready_dot, LV_OBJ_FLAG_HIDDEN);
    usb_status = create_label(header, "USB 未连接");
    lv_obj_set_style_text_color(usb_status, lv_color_hex(SHORTCUT_COLOR_MUTED), 0);
    lv_obj_align_to(usb_status, title, LV_ALIGN_OUT_RIGHT_MID, 36, 0);

    lv_obj_t *home = create_button(header, 0xF44336);
    lv_obj_set_style_radius(home, 6, 0);
    lv_obj_set_size(home, 112, 38);
    lv_obj_align(home, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_center(create_label(home, "返回主页"));
    lv_obj_add_event_cb(home, close_clicked, LV_EVENT_CLICKED, NULL);

    for (unsigned int i = 0; i < sizeof(groups) / sizeof(groups[0]); i++)
    {
        // 竖线和标题共用左侧网格，分别靠左、靠右，与对应键帽垂直居中。
        lv_obj_t *accent = lv_obj_create(page);
        lv_obj_remove_style_all(accent);
        lv_obj_clear_flag(accent, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(accent, 4, 28);
        lv_obj_set_style_radius(accent, 2, 0);
        lv_obj_set_style_bg_color(accent, lv_color_hex(groups[i].color), 0);
        lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
        lv_obj_set_grid_cell(accent, LV_GRID_ALIGN_START, 0, 1,
                            LV_GRID_ALIGN_CENTER, 1U + i, 1);
        lv_obj_t *group_title = create_label(page, groups[i].title);
        lv_obj_set_style_text_color(group_title, lv_color_hex(SHORTCUT_COLOR_MUTED), 0);
        lv_obj_set_grid_cell(group_title, LV_GRID_ALIGN_END, 0, 1,
                            LV_GRID_ALIGN_CENTER, 1U + i, 1);
    }

    for (unsigned int i = 0; i < SHORTCUT_ACTION_COUNT; i++)
    {
        actions[i] = (shortcut_action_t)i;
        lv_obj_t *button = create_button(page, 0xF36849);
        buttons[i] = button;
        lv_obj_clear_flag(button, LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_set_ext_click_area(button, 2);
        lv_obj_set_style_radius(button, 9, 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(0x56555A), 0);
        lv_obj_set_style_border_color(button, lv_color_hex(0x454449), 0);
        lv_obj_set_style_border_color(button, lv_color_hex(0xD65337), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(button, lv_color_hex(0x403F44), LV_STATE_DISABLED);
        // 用 3 px 底边表现键帽厚度，按下时键面下移 2 px。
        lv_obj_set_style_shadow_width(button, 1, 0);
        lv_obj_set_style_shadow_color(button, lv_color_hex(0x38373C), 0);
        lv_obj_set_style_shadow_opa(button, LV_OPA_COVER, 0);
        lv_obj_set_style_shadow_ofs_y(button, 3, 0);
        lv_obj_set_style_shadow_ofs_y(button, 1, LV_STATE_PRESSED);
        lv_obj_set_style_translate_y(button, 2, LV_STATE_PRESSED);
        lv_obj_set_style_shadow_opa(button, LV_OPA_TRANSP, LV_STATE_DISABLED);
        lv_obj_set_style_text_color(button, lv_color_hex(0x252525), LV_STATE_PRESSED);
        lv_obj_add_state(button, LV_STATE_DISABLED);
        lv_obj_set_grid_cell(button, LV_GRID_ALIGN_STRETCH, 1U + i % 4U, 1,
                            LV_GRID_ALIGN_STRETCH, 1U + i / 4U, 1);
        const lv_coord_t name_y = shortcut_labels[i].key != NULL ? -16 : 0;
        // 图标和动作名共用 24 px 字体，作为一行整体居中。
        lv_obj_t *name = lv_label_create(button);
        lv_obj_set_style_text_font(name, &ui_font_chinese_24_4, 0);
        lv_label_set_text_fmt(name, "%s %s", shortcut_labels[i].icon, shortcut_labels[i].name);
        lv_obj_align(name, LV_ALIGN_CENTER, 0, name_y);
        if (shortcut_labels[i].key != NULL)
        {
            lv_obj_t *key = create_label(button, shortcut_labels[i].key);
            lv_obj_set_style_text_opa(key, LV_OPA_70, 0);
            lv_obj_align(key, LV_ALIGN_CENTER, 0, 16);
        }
        if (i == SHORTCUT_VOLUME_DOWN || i == SHORTCUT_VOLUME_UP)
        {
            // 短按只发送一步，长按起始及连发各发送一步，抬手时结束。
            lv_obj_add_event_cb(button, shortcut_triggered, LV_EVENT_SHORT_CLICKED, &actions[i]);
            lv_obj_add_event_cb(button, shortcut_triggered, LV_EVENT_LONG_PRESSED, &actions[i]);
            lv_obj_add_event_cb(button, shortcut_triggered, LV_EVENT_LONG_PRESSED_REPEAT, &actions[i]);
        }
        else
        {
            lv_obj_add_event_cb(button, shortcut_triggered, LV_EVENT_CLICKED, &actions[i]);
        }
    }

    usb_ready = false;
    busy_feedback = false;
    status_timer = lv_timer_create(refresh_status, 100, NULL);
    lv_obj_add_event_cb(page, page_deleted, LV_EVENT_DELETE, NULL);
    refresh_status(NULL);
}
