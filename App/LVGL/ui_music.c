#include "ui_music.h"
#include "music_service.h"
#include "settings_service.h"
#include "audio_spectrum_service.h"
#include "ui_fonts.h"
#include "ui_images.h"
#include <math.h>
#include <string.h>

#define SPECTRUM_BAR_COUNT 16U
#define SPECTRUM_MAIN_BANDS 4U
#define SPECTRUM_COLOR_COUNT 5U
#define SPECTRUM_WATERFALL_ROWS 18U
#define SPECTRUM_CURVE_POINTS 64U
#define SPECTRUM_PEAK_HOLD_FRAMES 10U
#define MUSIC_LIST_PAGE_SIZE 16U

typedef enum
{
    SPECTRUM_VIEW_RING,
    SPECTRUM_VIEW_BARS,
    SPECTRUM_VIEW_WAVE,
    SPECTRUM_VIEW_EQUALIZER,
    SPECTRUM_VIEW_PEAK_HOLD,
    SPECTRUM_VIEW_CURVE,
    SPECTRUM_VIEW_MOUNTAIN,
    SPECTRUM_VIEW_WATERFALL,
    SPECTRUM_VIEW_COUNT
} spectrum_view_t;

/* 视觉参考LVGL music demo：唱片、镜像环形频谱和曲目列表；数据均来自真实服务。 */
typedef struct
{
    lv_obj_t *root;
    lv_obj_t *disc;
    lv_obj_t *record;
    lv_obj_t *cover;
    lv_obj_t *title;
    lv_obj_t *status;
    lv_obj_t *time;
    lv_obj_t *duration;
    lv_obj_t *list;
    lv_obj_t *list_empty;
    lv_obj_t *list_previous;
    lv_obj_t *list_next;
    lv_obj_t *list_page_text;
    lv_obj_t *play_text;
    lv_obj_t *mode_icon;
    lv_obj_t *mode_overlay;
    lv_obj_t *volume;
    lv_obj_t *volume_text;
    lv_obj_t *volume_speaker;
    lv_obj_t *volume_button;
    lv_obj_t *volume_overlay;
    lv_obj_t *track_count;
    lv_obj_t *source;
    lv_obj_t *source_pill;
    lv_obj_t *source_dot;
    lv_obj_t *spectrum_view_text;
    lv_obj_t *progress;
    lv_timer_t *timer;
    uint32_t list_version;
    uint32_t drag_playback_id;
    uint32_t drag_duration;
    uint16_t rotation;
    uint16_t list_track;
    uint16_t list_page;
    uint16_t rendered_page;
    music_state_t list_state;
    bool list_has_current;
    uint8_t mode;
    uint8_t volume_value;
    bool request_failed;
    audio_spectrum_snapshot_t spectrum;
    uint8_t spectrum_main[SPECTRUM_MAIN_BANDS];
    uint8_t spectrum_previous[SPECTRUM_MAIN_BANDS];
    uint8_t spectrum_peak[SPECTRUM_BAR_COUNT];
    uint8_t spectrum_peak_hold[SPECTRUM_BAR_COUNT];
    uint8_t spectrum_waterfall[SPECTRUM_WATERFALL_ROWS][SPECTRUM_BAR_COUNT];
    uint32_t spectrum_lane;
    uint32_t spectrum_lane_target;
    uint32_t spectrum_waterfall_frame;
    uint32_t spectrum_waterfall_playback_id;
    uint32_t spectrum_peak_frame;
    uint32_t spectrum_peak_playback_id;
    uint8_t spectrum_view;
    bool spectrum_initialized;
    bool spectrum_waterfall_initialized;
} music_ui_t;
static music_ui_t ui;

static lv_obj_t *panel(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_set_style_bg_color(obj, lv_color_white(), 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(0xE4EAF1), 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_radius(obj, 8, 0);
    lv_obj_set_style_pad_all(obj, 8, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static void command_cb(lv_event_t *event)
{
    music_command_t command = (music_command_t)(uintptr_t)lv_event_get_user_data(event);
    uint32_t value = command == MUSIC_PLAY ? (uint32_t)lv_obj_get_index(lv_event_get_target(event)) : 0;
    ui.request_failed = !music_service_command(command, value);
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, music_command_t command)
{
    lv_obj_t *obj = lv_btn_create(parent);
    lv_obj_set_size(obj, 54, 44);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0xE6F0FF), 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(0x2196F3), 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x2196F3), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(obj, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 6, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_text_font(obj, &ui_font_chinese_24_4, 0);
    lv_obj_add_event_cb(obj, command_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)command);
    lv_obj_t *label = lv_label_create(obj);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return label;
}

/* 播放键突出主操作，其余按键用轻底色分组；统一圆角和按下反馈。 */
static lv_obj_t *playback_button(lv_obj_t *parent, const char *text, music_command_t command)
{
    lv_obj_t *label = button(parent, text, command);
    lv_obj_t *obj = lv_obj_get_parent(label);
    lv_obj_set_size(obj, 48, 48);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(obj, lv_color_white(), 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(0x3C5875), 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(0xE0E8F2), 0);
    lv_obj_set_style_translate_y(obj, 1, LV_STATE_PRESSED);

    if (command == MUSIC_TOGGLE)
    {
        lv_obj_set_size(obj, 60, 60);
        lv_obj_set_style_bg_color(obj, lv_color_hex(0x2196F3), 0);
        lv_obj_set_style_text_color(obj, lv_color_white(), 0);
        lv_obj_set_style_border_width(obj, 0, 0);
        lv_obj_set_style_bg_color(obj, lv_color_hex(0x1976D2), LV_STATE_PRESSED);
        lv_obj_set_style_shadow_color(obj, lv_color_hex(0x2196F3), 0);
        lv_obj_set_style_shadow_width(obj, 8, 0);
        lv_obj_set_style_shadow_opa(obj, LV_OPA_20, 0);
        lv_obj_set_style_shadow_width(obj, 2, LV_STATE_PRESSED);
    }
    return label;
}

/* 播放模式只切换图片，按钮和菜单使用同一组资源。 */
static const lv_img_dsc_t *mode_image_get(uint8_t mode)
{
    switch (mode)
    {
    case MUSIC_PLAY_MODE_SHUFFLE: return &ui_img_music_shuffle;
    case MUSIC_PLAY_MODE_REPEAT_ONE: return &ui_img_music_repeat_one;
    default: return &ui_img_music_order;
    }
}

static void mode_overlay_cb(lv_event_t *event)
{
    if (lv_event_get_target(event) != ui.mode_overlay) return;
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) lv_obj_del(ui.mode_overlay);
    else if (lv_event_get_code(event) == LV_EVENT_DELETE)
    {
        ui.mode_overlay = NULL;
        if (ui.mode_icon != NULL) lv_obj_clear_state(ui.mode_icon, LV_STATE_CHECKED);
    }
}

static void mode_select_cb(lv_event_t *event)
{
    uint8_t mode = (uint8_t)(uintptr_t)lv_event_get_user_data(event);
    ui.request_failed = !music_service_command(MUSIC_MODE, mode);
    if (!ui.request_failed)
    {
        ui.mode = mode;
        lv_obj_set_style_bg_img_src(ui.mode_icon, mode_image_get(ui.mode), 0);
    }
    lv_obj_del(ui.mode_overlay);
}

static lv_obj_t *mode_option(lv_obj_t *parent, const char *text, uint8_t mode)
{
    lv_obj_t *row = lv_btn_create(parent);
    lv_obj_set_size(row, LV_SIZE_CONTENT, 52);
    lv_obj_set_style_radius(row, 8, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_set_style_bg_color(row, lv_color_white(), 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(0xF0F4F8), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(row, lv_color_hex(0xE6F0FF), LV_STATE_CHECKED);
    lv_obj_set_style_text_color(row, lv_color_hex(0x243247), 0);
    lv_obj_set_style_text_color(row, lv_color_hex(0x2196F3), LV_STATE_CHECKED);
    lv_obj_set_style_pad_hor(row, 8, 0);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *icon = lv_img_create(row);
    lv_img_set_src(icon, mode_image_get(mode));
    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, text);
    if (mode == ui.mode) lv_obj_add_state(row, LV_STATE_CHECKED);
    lv_obj_add_event_cb(row, mode_select_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)mode);
    return row;
}

static void mode_popup_cb(lv_event_t *event)
{
    (void)event;
    if (ui.mode_overlay != NULL)
    {
        lv_obj_del(ui.mode_overlay);
        return;
    }
    if (ui.volume_overlay != NULL) lv_obj_del(ui.volume_overlay);
    ui.mode_overlay = lv_obj_create(ui.root);
    lv_obj_remove_style_all(ui.mode_overlay);
    lv_obj_add_flag(ui.mode_overlay, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(ui.mode_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(ui.mode_overlay, lv_pct(100), lv_pct(100));
    lv_obj_center(ui.mode_overlay);
    lv_obj_add_event_cb(ui.mode_overlay, mode_overlay_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ui.mode_overlay, mode_overlay_cb, LV_EVENT_DELETE, NULL);

    lv_obj_t *popup = lv_obj_create(ui.mode_overlay);
    lv_obj_set_size(popup, LV_SIZE_CONTENT, 180);
    lv_obj_set_style_bg_color(popup, lv_color_white(), 0);
    lv_obj_set_style_border_color(popup, lv_color_hex(0xE4EAF1), 0);
    lv_obj_set_style_border_width(popup, 1, 0);
    lv_obj_set_style_radius(popup, 12, 0);
    lv_obj_set_style_shadow_width(popup, 16, 0);
    lv_obj_set_style_shadow_opa(popup, LV_OPA_20, 0);
    lv_obj_set_style_pad_all(popup, 7, 0);
    lv_obj_set_style_pad_row(popup, 4, 0);
    lv_obj_set_flex_flow(popup, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(popup, LV_OBJ_FLAG_SCROLLABLE);
    mode_option(popup, "随机播放", MUSIC_PLAY_MODE_SHUFFLE);
    mode_option(popup, "顺序播放", MUSIC_PLAY_MODE_ORDER);
    mode_option(popup, "单曲循环", MUSIC_PLAY_MODE_REPEAT_ONE);
    lv_obj_add_state(ui.mode_icon, LV_STATE_CHECKED);
    lv_obj_update_layout(ui.root);
    lv_obj_align_to(popup, ui.mode_icon, LV_ALIGN_OUT_TOP_LEFT, 0, -10);
}

static const lv_img_dsc_t *volume_image_get(uint8_t volume)
{
    return volume == 0 ? &ui_img_music_volume_cross : &ui_img_music_volume_high;
}

/* 同步控制栏与音量弹窗的显示。 */
static void volume_update_widgets(uint8_t volume)
{
    bool was_muted = ui.volume_value == 0;
    ui.volume_value = volume > 100 ? 100 : volume;
    if (was_muted != (ui.volume_value == 0))
    {
        const lv_img_dsc_t *image = volume_image_get(ui.volume_value);
        lv_obj_set_style_bg_img_src(ui.volume_button, image, 0);
        if (ui.volume_speaker != NULL)
            lv_obj_set_style_bg_img_src(ui.volume_speaker, image, 0);
    }
    if (ui.volume != NULL && lv_slider_get_value(ui.volume) != ui.volume_value)
        lv_slider_set_value(ui.volume, ui.volume_value, LV_ANIM_OFF);
    if (ui.volume_text != NULL)
        lv_label_set_text_fmt(ui.volume_text, "%u%%", ui.volume_value);
}

/* 更新界面并把新音量提交给音乐服务。 */
static void volume_request(uint8_t volume)
{
    ui.request_failed = !settings_service_set_volume(volume);
    if (!ui.request_failed) volume_update_widgets(volume);
}

static void volume_cb(lv_event_t *event)
{
    volume_request((uint8_t)lv_slider_get_value(lv_event_get_target(event)));
}

static void volume_save_cb(lv_event_t *event)
{
    (void)event;
    (void)settings_service_save();
}

static void volume_toggle_cb(lv_event_t *event)
{
    (void)event;
    ui.request_failed = !settings_service_toggle_mute();
    if (!ui.request_failed)
    {
        settings_snapshot_t settings;
        settings_service_get_snapshot(&settings);
        volume_update_widgets(settings.volume);
        (void)settings_service_save();
    }
}

static void volume_overlay_cb(lv_event_t *event)
{
    if (lv_event_get_target(event) != ui.volume_overlay) return;
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) lv_obj_del(ui.volume_overlay);
    else if (lv_event_get_code(event) == LV_EVENT_DELETE)
    {
        /* 弹层销毁后，刷新定时器不能再访问其中的滑条和标签。 */
        ui.volume_overlay = ui.volume = ui.volume_text = ui.volume_speaker = NULL;
        if (ui.volume_button != NULL) lv_obj_clear_state(ui.volume_button, LV_STATE_CHECKED);
    }
}

static void volume_popup_cb(lv_event_t *event)
{
    (void)event;
    if (ui.volume_overlay != NULL)
    {
        lv_obj_del(ui.volume_overlay);
        return;
    }
    if (ui.mode_overlay != NULL) lv_obj_del(ui.mode_overlay);
    /* 透明遮罩只负责收起弹窗，避免点击外部时误触其他播放操作。 */
    ui.volume_overlay = lv_obj_create(ui.root);
    lv_obj_remove_style_all(ui.volume_overlay);
    lv_obj_add_flag(ui.volume_overlay, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(ui.volume_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(ui.volume_overlay, lv_pct(100), lv_pct(100));
    lv_obj_center(ui.volume_overlay);
    lv_obj_add_event_cb(ui.volume_overlay, volume_overlay_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ui.volume_overlay, volume_overlay_cb, LV_EVENT_DELETE, NULL);
    lv_obj_t *popup = lv_obj_create(ui.volume_overlay);
    lv_obj_remove_style_all(popup);
    lv_obj_add_flag(popup, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(popup, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(popup, 94, 232);
    lv_obj_set_style_radius(popup, 12, 0);
    lv_obj_set_style_bg_color(popup, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(popup, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(popup, lv_color_hex(0xE4EAF1), 0);
    lv_obj_set_style_border_width(popup, 1, 0);
    lv_obj_set_style_shadow_width(popup, 16, 0);
    lv_obj_set_style_shadow_opa(popup, LV_OPA_20, 0);
    lv_obj_set_style_text_color(popup, lv_color_hex(0x243247), 0);
    ui.volume = lv_slider_create(popup);
    lv_obj_remove_style_all(ui.volume);
    lv_obj_set_size(ui.volume, 4, 126);
    lv_obj_align(ui.volume, LV_ALIGN_TOP_MID, 0, 20);
    lv_obj_set_ext_click_area(ui.volume, 16);
    lv_obj_set_style_bg_opa(ui.volume, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui.volume, lv_color_hex(0xE6F0FF), LV_PART_MAIN);
    lv_obj_set_style_radius(ui.volume, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui.volume, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(ui.volume, lv_color_hex(0x2196F3), LV_PART_INDICATOR);
    lv_obj_set_style_radius(ui.volume, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(ui.volume, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_bg_color(ui.volume, lv_color_hex(0x2196F3), LV_PART_KNOB);
    lv_obj_set_style_radius(ui.volume, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_pad_all(ui.volume, 4, LV_PART_KNOB);
    lv_slider_set_range(ui.volume, 0, 100);
    lv_slider_set_value(ui.volume, ui.volume_value, LV_ANIM_OFF);
    lv_obj_add_event_cb(ui.volume, volume_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ui.volume, volume_save_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(ui.volume, volume_save_cb, LV_EVENT_PRESS_LOST, NULL);
    ui.volume_text = lv_label_create(popup);
    lv_label_set_text_fmt(ui.volume_text, "%u%%", ui.volume_value);
    lv_obj_align(ui.volume_text, LV_ALIGN_TOP_MID, 0, 154);
    lv_obj_t *divider = lv_obj_create(popup);
    lv_obj_remove_style_all(divider);
    lv_obj_set_size(divider, lv_pct(78), 1);
    lv_obj_align(divider, LV_ALIGN_TOP_MID, 0, 190);
    lv_obj_set_style_bg_opa(divider, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(divider, lv_color_hex(0xE4EAF1), 0);
    ui.volume_speaker = lv_btn_create(popup);
    lv_obj_set_size(ui.volume_speaker, 64, 32);
    lv_obj_set_style_radius(ui.volume_speaker, 8, 0);
    lv_obj_set_style_shadow_width(ui.volume_speaker, 0, 0);
    lv_obj_set_style_bg_color(ui.volume_speaker, lv_color_hex(0xF3F7FD), 0);
    lv_obj_set_style_bg_color(ui.volume_speaker, lv_color_hex(0x2196F3), LV_STATE_PRESSED);
    lv_obj_set_style_bg_img_src(ui.volume_speaker, volume_image_get(ui.volume_value), 0);
    lv_obj_set_style_bg_img_recolor(ui.volume_speaker, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_set_style_bg_img_recolor_opa(ui.volume_speaker, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_add_event_cb(ui.volume_speaker, volume_toggle_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_align(ui.volume_speaker, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_obj_add_state(ui.volume_button, LV_STATE_CHECKED);
    lv_obj_update_layout(ui.root);
    lv_obj_align_to(popup, ui.volume_button, LV_ALIGN_OUT_TOP_MID, 0, -10);
}

static void home_cb(lv_event_t *event)
{
    (void)event;
    lv_obj_del(ui.root);
}

static void deleted_cb(lv_event_t *event)
{
    if (lv_event_get_target(event) != ui.root) return;
    /* 页面离开仅停止UI定时器；播放由服务独立拥有。 */
    if (ui.timer != NULL) lv_timer_del(ui.timer);
    memset(&ui, 0, sizeof(ui));
}

/* 合并实时FFT频段，并放大相邻画面之间的上升沿，让鼓点和重音更清楚。 */
/* 强瞬态进入柔压缩区，为频谱顶部保留动态余量。 */
static uint8_t spectrum_limit_level(unsigned level)
{
    if (level > 100U) level = 100U;
    if (level > 70U) level = 70U + (level - 70U) / 2U;
    return (uint8_t)level;
}

static void spectrum_update_main_levels(bool playing)
{
    const unsigned source_per_band = MUSIC_SPECTRUM_BANDS / SPECTRUM_MAIN_BANDS;
    bool bass_hit = false;
    uint8_t bass = 0;
    for (unsigned band = 0; band < SPECTRUM_MAIN_BANDS; band++)
    {
        unsigned sum = 0;
        uint8_t peak = 0;
        for (unsigned i = 0; i < source_per_band; i++)
        {
            uint8_t level = ui.spectrum.levels[band * source_per_band + i];
            sum += level;
            if (level > peak) peak = level;
        }
        uint8_t raw = (uint8_t)((sum / source_per_band + peak * 3U) / 4U);
        if (!ui.spectrum_initialized)
            ui.spectrum_main[band] = spectrum_limit_level(raw);
        else
        {
            unsigned target = raw;
            if (raw > ui.spectrum_previous[band])
                target += (raw - ui.spectrum_previous[band]) * 2U;
            target = spectrum_limit_level(target);
            uint8_t current = ui.spectrum_main[band];
            ui.spectrum_main[band] = target >= current ? (uint8_t)target :
                                      (uint8_t)((current + target) / 2U);
        }
        if (band == 0)
        {
            bass = raw;
            bass_hit = ui.spectrum_initialized && raw > 45U && raw > ui.spectrum_previous[band] + 4U;
        }
        ui.spectrum_previous[band] = raw;
    }
    if (playing)
    {
        if (bass_hit)
            ui.spectrum_lane_target += (2U + ui.spectrum.frames % 3U) * 256U;
        else if (bass < 35U)
            ui.spectrum_lane_target += 8U;
        uint32_t distance = ui.spectrum_lane_target - ui.spectrum_lane;
        ui.spectrum_lane += distance > 16U ? (distance + 7U) / 8U : distance;
    }
    ui.spectrum_initialized = true;
}

/* 按 LVGL Music Demo 的方式，把四个主频段用余弦曲线扩散到相邻柱条。 */
static void spectrum_visual_levels(uint8_t bars[SPECTRUM_BAR_COUNT])
{
    static const uint8_t widths[SPECTRUM_MAIN_BANDS] = {16, 6, 3, 2};
    uint8_t base[SPECTRUM_BAR_COUNT] = {0};
    for (unsigned band = 0; band < SPECTRUM_MAIN_BANDS; band++)
    {
        unsigned width = widths[band];
        int center = (int)(band * (SPECTRUM_BAR_COUNT / SPECTRUM_MAIN_BANDS));
        for (unsigned i = 0; i < width; i++)
        {
            int index = center - (int)(width / 2U) + (int)i;
            if (index < 0) index += SPECTRUM_BAR_COUNT;
            if (index >= SPECTRUM_BAR_COUNT) index -= SPECTRUM_BAR_COUNT;
            float weight = 0.5f - 0.5f * cosf(6.28318530718f * i / width);
            unsigned contribution = (unsigned)(ui.spectrum_main[band] * weight + 0.5f);
            /* 柔性叠加可避免相邻频段重叠时直接截断到100。 */
            unsigned level = base[index] + contribution - base[index] * contribution / 100U;
            base[index] = level > 100U ? 100U : (uint8_t)level;
        }
    }
    unsigned offset = (ui.spectrum_lane >> 8) % SPECTRUM_BAR_COUNT;
    unsigned mix = ui.spectrum_lane & 255U;
    for (unsigned i = 0; i < SPECTRUM_BAR_COUNT; i++)
    {
        unsigned first = (i + offset) % SPECTRUM_BAR_COUNT;
        unsigned second = (first + 1U) % SPECTRUM_BAR_COUNT;
        bars[i] = (uint8_t)((base[first] * (256U - mix) + base[second] * mix + 128U) >> 8);
    }
}

/* 固定频率均衡器：每根柱合并两个相邻 FFT 频带，始终从左低频排到右高频。 */
static void spectrum_equalizer_levels(uint8_t bars[SPECTRUM_BAR_COUNT])
{
    const unsigned source_per_bar = MUSIC_SPECTRUM_BANDS / SPECTRUM_BAR_COUNT;
    for (unsigned bar = 0; bar < SPECTRUM_BAR_COUNT; bar++)
    {
        unsigned sum = 0;
        uint8_t peak = 0;
        for (unsigned i = 0; i < source_per_bar; i++)
        {
            uint8_t level = ui.spectrum.levels[bar * source_per_bar + i];
            sum += level;
            if (level > peak) peak = level;
        }
        /* 平均值保持频带稳定，峰值让鼓点和高音瞬态仍有明显跳动。 */
        bars[bar] = spectrum_limit_level((sum / source_per_bar + peak) / 2U);
    }
}

/* 峰值上升时立即跟随，保持约 330 ms 后逐帧回落；切歌时清除旧峰值。 */
static void spectrum_update_peak_hold(bool playing, uint32_t playback_id)
{
    uint8_t bars[SPECTRUM_BAR_COUNT];
    if (playback_id != ui.spectrum_peak_playback_id)
    {
        memset(ui.spectrum_peak, 0, sizeof(ui.spectrum_peak));
        memset(ui.spectrum_peak_hold, 0, sizeof(ui.spectrum_peak_hold));
        ui.spectrum_peak_playback_id = playback_id;
        ui.spectrum_peak_frame = 0;
    }
    if (!playing || ui.spectrum.frames == ui.spectrum_peak_frame) return;

    spectrum_equalizer_levels(bars);
    for (unsigned i = 0; i < SPECTRUM_BAR_COUNT; i++)
    {
        if (bars[i] >= ui.spectrum_peak[i])
        {
            ui.spectrum_peak[i] = bars[i];
            ui.spectrum_peak_hold[i] = SPECTRUM_PEAK_HOLD_FRAMES;
        }
        else if (ui.spectrum_peak_hold[i] > 0U)
        {
            ui.spectrum_peak_hold[i]--;
        }
        else
        {
            unsigned fall = ui.spectrum_peak[i] > bars[i] + 20U ? 3U : 2U;
            ui.spectrum_peak[i] = ui.spectrum_peak[i] > fall ?
                                  (uint8_t)(ui.spectrum_peak[i] - fall) : 0U;
            if (ui.spectrum_peak[i] < bars[i]) ui.spectrum_peak[i] = bars[i];
        }
    }
    ui.spectrum_peak_frame = ui.spectrum.frames;
}

/* 每个新 FFT 快照追加一行，最新频谱位于底部，历史随时间向上移动。 */
static void spectrum_update_waterfall(bool playing, uint32_t playback_id)
{
    if (playback_id != ui.spectrum_waterfall_playback_id)
    {
        memset(ui.spectrum_waterfall, 0, sizeof(ui.spectrum_waterfall));
        ui.spectrum_waterfall_playback_id = playback_id;
        ui.spectrum_waterfall_initialized = false;
    }
    if (!playing || (ui.spectrum_waterfall_initialized &&
                     ui.spectrum.frames == ui.spectrum_waterfall_frame)) return;
    memmove(ui.spectrum_waterfall[0], ui.spectrum_waterfall[1],
            sizeof(ui.spectrum_waterfall) - sizeof(ui.spectrum_waterfall[0]));
    spectrum_equalizer_levels(ui.spectrum_waterfall[SPECTRUM_WATERFALL_ROWS - 1U]);
    ui.spectrum_waterfall_frame = ui.spectrum.frames;
    ui.spectrum_waterfall_initialized = true;
}

static lv_color_t spectrum_bar_color(unsigned index)
{
    static const uint32_t palette[SPECTRUM_COLOR_COUNT] =
    {
        0x26C6DA, 0x29B6F6, 0x2196F3, 0x536DFE, 0x7E57C2
    };
    unsigned color = index * SPECTRUM_COLOR_COUNT / SPECTRUM_BAR_COUNT;
    return lv_color_hex(palette[color]);
}

/* 柱状模式复用环形频谱的 16 个可视化值，不增加 FFT 计算。 */
static void spectrum_draw_columns(lv_draw_ctx_t *draw, const lv_area_t *area,
                                  const uint8_t bars[SPECTRUM_BAR_COUNT])
{
    const lv_coord_t side = 8;
    const lv_coord_t bottom = 12;
    const lv_coord_t gap = 3;
    lv_coord_t content_width = lv_area_get_width(area) - side * 2;
    lv_coord_t bar_width = (content_width - gap * (SPECTRUM_BAR_COUNT - 1U)) /
                           SPECTRUM_BAR_COUNT;
    lv_coord_t used_width = bar_width * SPECTRUM_BAR_COUNT +
                            gap * (SPECTRUM_BAR_COUNT - 1U);
    lv_coord_t x = area->x1 + side + (content_width - used_width) / 2;
    lv_coord_t baseline = area->y2 - bottom;
    lv_draw_rect_dsc_t column;
    lv_draw_rect_dsc_init(&column);
    column.radius = LV_RADIUS_CIRCLE;
    for (unsigned i = 0; i < SPECTRUM_BAR_COUNT; i++)
    {
        lv_coord_t height = bars[i] == 0U ? 4 : 6 + (lv_coord_t)bars[i] * 140 / 100;
        lv_area_t coords = {x, baseline - height + 1, x + bar_width - 1, baseline};
        column.bg_color = spectrum_bar_color(i);
        column.bg_opa = bars[i] == 0U ? LV_OPA_20 : LV_OPA_COVER;
        lv_draw_rect(draw, &column, &coords);
        x += bar_width + gap;
    }
}

/* 在实时均衡柱上方绘制独立峰值帽，突出短促鼓点与瞬态高频。 */
static void spectrum_draw_peak_hold(lv_draw_ctx_t *draw, const lv_area_t *area,
                                    const uint8_t bars[SPECTRUM_BAR_COUNT])
{
    const lv_coord_t side = 8;
    const lv_coord_t bottom = 12;
    const lv_coord_t gap = 3;
    lv_coord_t content_width = lv_area_get_width(area) - side * 2;
    lv_coord_t bar_width = (content_width - gap * (SPECTRUM_BAR_COUNT - 1U)) /
                           SPECTRUM_BAR_COUNT;
    lv_coord_t used_width = bar_width * SPECTRUM_BAR_COUNT +
                            gap * (SPECTRUM_BAR_COUNT - 1U);
    lv_coord_t x = area->x1 + side + (content_width - used_width) / 2;
    lv_coord_t baseline = area->y2 - bottom;
    lv_draw_rect_dsc_t marker;

    spectrum_draw_columns(draw, area, bars);
    lv_draw_rect_dsc_init(&marker);
    marker.radius = LV_RADIUS_CIRCLE;
    marker.bg_color = lv_color_hex(0xFFB74D);
    marker.bg_opa = LV_OPA_COVER;
    for (unsigned i = 0; i < SPECTRUM_BAR_COUNT; i++)
    {
        lv_coord_t peak_height = ui.spectrum_peak[i] == 0U ? 4 :
                                 6 + (lv_coord_t)ui.spectrum_peak[i] * 140 / 100;
        lv_coord_t y = baseline - peak_height - 3;
        lv_area_t coords = {x, y, x + bar_width - 1, y + 2};
        lv_draw_rect(draw, &marker, &coords);
        x += bar_width + gap;
    }
}

/* Catmull-Rom 插值保留各频带峰谷，同时避免逐点直连产生折角。 */
static void spectrum_curve_points(const lv_area_t *area,
                                  const uint8_t bars[SPECTRUM_BAR_COUNT],
                                  lv_point_t points[SPECTRUM_CURVE_POINTS])
{
    const lv_coord_t side = 12;
    const lv_coord_t bottom = 12;
    lv_coord_t width = lv_area_get_width(area) - side * 2;
    lv_coord_t baseline = area->y2 - bottom;
    for (unsigned i = 0; i < SPECTRUM_CURVE_POINTS; i++)
    {
        float position = (float)i * (SPECTRUM_BAR_COUNT - 1U) / (SPECTRUM_CURVE_POINTS - 1U);
        unsigned index = (unsigned)position;
        float t = position - index;
        unsigned i0 = index > 0U ? index - 1U : index;
        unsigned i1 = index;
        unsigned i2 = index + 1U < SPECTRUM_BAR_COUNT ? index + 1U : index;
        unsigned i3 = index + 2U < SPECTRUM_BAR_COUNT ? index + 2U : i2;
        float p0 = bars[i0];
        float p1 = bars[i1];
        float p2 = bars[i2];
        float p3 = bars[i3];
        float level = 0.5f * ((2.0f * p1) + (-p0 + p2) * t +
                             (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t +
                             (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t * t * t);
        if (level < 0.0f) level = 0.0f;
        if (level > 100.0f) level = 100.0f;
        lv_coord_t height = level < 1.0f ? 4 : 6 + (lv_coord_t)(level * 1.4f);
        points[i].x = area->x1 + side + (lv_coord_t)(i * width / (SPECTRUM_CURVE_POINTS - 1U));
        points[i].y = baseline - height;
    }
}

static void spectrum_draw_frequency_curve(lv_draw_ctx_t *draw, const lv_area_t *area,
                                          const uint8_t bars[SPECTRUM_BAR_COUNT], bool fill)
{
    lv_point_t points[SPECTRUM_CURVE_POINTS];
    spectrum_curve_points(area, bars, points);
    if (fill)
    {
        lv_coord_t baseline = area->y2 - 12;
        lv_draw_rect_dsc_t mountain;
        lv_draw_rect_dsc_init(&mountain);
        mountain.bg_opa = (lv_opa_t)70;
        /* LVGL 8.3 只支持凸多边形，按相邻采样点拆成凸四边形填充。 */
        for (unsigned i = 1; i < SPECTRUM_CURVE_POINTS; i++)
        {
            lv_point_t segment[4] =
            {
                points[i - 1U], points[i],
                {points[i].x, baseline}, {points[i - 1U].x, baseline}
            };
            unsigned color_index = (i - 1U) * SPECTRUM_BAR_COUNT /
                                   (SPECTRUM_CURVE_POINTS - 1U);
            mountain.bg_color = spectrum_bar_color(color_index);
            lv_draw_polygon(draw, &mountain, segment, 4);
        }
    }
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = 3;
    line.round_start = 1;
    line.round_end = 1;
    for (unsigned i = 1; i < SPECTRUM_CURVE_POINTS; i++)
    {
        unsigned color_index = (i - 1U) * SPECTRUM_BAR_COUNT / (SPECTRUM_CURVE_POINTS - 1U);
        line.color = spectrum_bar_color(color_index);
        lv_draw_line(draw, &line, &points[i - 1U], &points[i]);
    }
}

/* 颜色表示频率位置，亮度表示能量；顶部最旧、底部最新。 */
static void spectrum_draw_waterfall(lv_draw_ctx_t *draw, const lv_area_t *area)
{
    const lv_coord_t side = 8;
    const lv_coord_t gap = 1;
    lv_coord_t content_width = lv_area_get_width(area) - side * 2;
    lv_coord_t content_height = lv_area_get_height(area) - side * 2;
    lv_coord_t cell_width = content_width / SPECTRUM_BAR_COUNT;
    lv_coord_t cell_height = content_height / SPECTRUM_WATERFALL_ROWS;
    lv_coord_t left = area->x1 + (lv_area_get_width(area) - cell_width * SPECTRUM_BAR_COUNT) / 2;
    lv_coord_t top = area->y1 + (lv_area_get_height(area) - cell_height * SPECTRUM_WATERFALL_ROWS) / 2;
    lv_draw_rect_dsc_t cell;
    lv_draw_rect_dsc_init(&cell);
    cell.radius = 2;
    for (unsigned row = 0; row < SPECTRUM_WATERFALL_ROWS; row++)
    {
        for (unsigned column = 0; column < SPECTRUM_BAR_COUNT; column++)
        {
            uint8_t level = ui.spectrum_waterfall[row][column];
            lv_area_t coords =
            {
                left + (lv_coord_t)column * cell_width,
                top + (lv_coord_t)row * cell_height,
                left + (lv_coord_t)(column + 1U) * cell_width - gap - 1,
                top + (lv_coord_t)(row + 1U) * cell_height - gap - 1
            };
            cell.bg_color = spectrum_bar_color(column);
            cell.bg_opa = level == 0U ? LV_OPA_10 : (lv_opa_t)(40U + level * 215U / 100U);
            lv_draw_rect(draw, &cell, &coords);
        }
    }
}

/* 波形模式将频谱包络映射到连续曲线，仍只消费现有的 16 个可视化值。 */
static void spectrum_draw_wave(lv_draw_ctx_t *draw, const lv_area_t *area,
                               const uint8_t bars[SPECTRUM_BAR_COUNT])
{
    const unsigned point_count = SPECTRUM_BAR_COUNT * 4U;
    const lv_coord_t side = 12;
    lv_coord_t width = lv_area_get_width(area) - side * 2;
    lv_coord_t center = (area->y1 + area->y2) / 2;
    float phase = (float)(ui.spectrum_lane & 1023U) * 6.28318530718f / 1024.0f;
    lv_point_t previous = {area->x1 + side, center};
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = 3;
    line.round_start = 1;
    line.round_end = 1;
    for (unsigned i = 0; i < point_count; i++)
    {
        float position = (float)i * (SPECTRUM_BAR_COUNT - 1U) / (point_count - 1U);
        unsigned envelope = (unsigned)position;
        unsigned next = envelope + 1U < SPECTRUM_BAR_COUNT ? envelope + 1U : envelope;
        float fraction = position - envelope;
        /* smoothstep 让相邻频带的振幅和斜率连续，避免折线出现尖角。 */
        float blend = fraction * fraction * (3.0f - 2.0f * fraction);
        float level = bars[envelope] + (bars[next] - bars[envelope]) * blend;
        float amplitude = 4.0f + level * 0.68f;
        float angle = phase + (float)i * 25.1327412287f / (point_count - 1U);
        float sample = sinf(angle) * amplitude;
        lv_point_t point =
        {
            area->x1 + side + (lv_coord_t)(i * width / (point_count - 1U)),
            center + (lv_coord_t)sample
        };
        if (i > 0U)
        {
            unsigned color_index = (i - 1U) * SPECTRUM_BAR_COUNT / (point_count - 1U);
            line.color = spectrum_bar_color(color_index);
            line.opa = level < 1.0f ? LV_OPA_40 : LV_OPA_COVER;
            lv_draw_line(draw, &line, &previous, &point);
        }
        previous = point;
    }
}

static void spectrum_draw(lv_event_t *event)
{
    lv_obj_t *obj = lv_event_get_target(event);
    lv_draw_ctx_t *draw = lv_event_get_draw_ctx(event);
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    int cx = (area.x1 + area.x2) / 2;
    int cy = (area.y1 + area.y2) / 2;
    uint8_t bars[SPECTRUM_BAR_COUNT];
    spectrum_visual_levels(bars);
    if (ui.spectrum_view == SPECTRUM_VIEW_WATERFALL)
    {
        spectrum_draw_waterfall(draw, &area);
        return;
    }
    if (ui.spectrum_view == SPECTRUM_VIEW_EQUALIZER)
    {
        spectrum_equalizer_levels(bars);
        spectrum_draw_columns(draw, &area, bars);
        return;
    }
    if (ui.spectrum_view == SPECTRUM_VIEW_PEAK_HOLD)
    {
        spectrum_equalizer_levels(bars);
        spectrum_draw_peak_hold(draw, &area, bars);
        return;
    }
    if (ui.spectrum_view == SPECTRUM_VIEW_CURVE ||
        ui.spectrum_view == SPECTRUM_VIEW_MOUNTAIN)
    {
        spectrum_equalizer_levels(bars);
        spectrum_draw_frequency_curve(draw, &area, bars,
                                      ui.spectrum_view == SPECTRUM_VIEW_MOUNTAIN);
        return;
    }
    if (ui.spectrum_view == SPECTRUM_VIEW_BARS)
    {
        spectrum_draw_columns(draw, &area, bars);
        return;
    }
    if (ui.spectrum_view == SPECTRUM_VIEW_WAVE)
    {
        spectrum_draw_wave(draw, &area, bars);
        return;
    }
    lv_draw_rect_dsc_t bar;
    lv_draw_rect_dsc_init(&bar);
    lv_point_t points[4];
    const float step = 3.14159265f / SPECTRUM_BAR_COUNT;
    const float gap = 0.025f;
    const float inner = 64.0f;
    for (unsigned i = 0; i < SPECTRUM_BAR_COUNT; i++)
    {
        uint8_t level = bars[i];
        /* 官方Demo使用线性幅度，保留不同强度之间的长度差。 */
        float length = level == 0 ? 4.0f : 6.0f + level * 0.28f;
        float outer = inner + length;
        float angle1 = i * step + gap;
        float angle2 = (i + 1U) * step - gap;
        float sin1 = sinf(angle1);
        float cos1 = cosf(angle1);
        float sin2 = sinf(angle2);
        float cos2 = cosf(angle2);
        points[0] = (lv_point_t){cx + (lv_coord_t)(sin1 * outer), cy - (lv_coord_t)(cos1 * outer)};
        points[1] = (lv_point_t){cx + (lv_coord_t)(sin1 * inner), cy - (lv_coord_t)(cos1 * inner)};
        points[2] = (lv_point_t){cx + (lv_coord_t)(sin2 * inner), cy - (lv_coord_t)(cos2 * inner)};
        points[3] = (lv_point_t){cx + (lv_coord_t)(sin2 * outer), cy - (lv_coord_t)(cos2 * outer)};
        bar.bg_color = spectrum_bar_color(i);
        bar.bg_opa = level == 0 ? LV_OPA_20 : LV_OPA_COVER;
        lv_draw_polygon(draw, &bar, points, 4);
        for (unsigned point = 0; point < 4; point++) points[point].x = 2 * cx - points[point].x;
        lv_draw_polygon(draw, &bar, points, 4);
    }
}

static void spectrum_view_cb(lv_event_t *event)
{
    (void)event;
    ui.spectrum_view = (ui.spectrum_view + 1U) % SPECTRUM_VIEW_COUNT;
    bool ring = ui.spectrum_view == SPECTRUM_VIEW_RING;
    static const char *labels[SPECTRUM_VIEW_COUNT] =
    {
        "环形频谱", "柱状频谱", "波形频谱", "均衡频谱", "峰值保持",
        "曲线频谱", "山脉频谱", "瀑布频谱"
    };
    lv_label_set_text(ui.spectrum_view_text, labels[ui.spectrum_view]);
    if (ring) lv_obj_clear_flag(ui.record, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(ui.record, LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(ui.disc);
}

static void track_play_cb(lv_event_t *event)
{
    uint32_t track = (uint32_t)(uintptr_t)lv_event_get_user_data(event);
    ui.request_failed = !music_service_command(MUSIC_PLAY, track);
}

static void track_row_create(unsigned track, char *name)
{
    const char *extension = strrchr(name, '.');
    const char *format = extension != NULL ? extension + 1 : "";
    lv_obj_t *row = lv_btn_create(ui.list);
    lv_obj_set_user_data(row, (void *)(uintptr_t)track);
    lv_obj_set_size(row, lv_pct(100), 54);
    lv_obj_set_style_bg_color(row, lv_color_white(), 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(0xE6F0FF), LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(row, lv_color_hex(0xF0F4F8), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_set_style_radius(row, 8, 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(0xEDF1F6), 0);
    lv_obj_set_style_pad_hor(row, 8, 0);
    lv_obj_set_style_pad_ver(row, 1, 0);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_set_style_text_font(row, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(row, lv_color_hex(0x243247), 0);
    lv_obj_set_style_text_color(row, lv_color_hex(0x2196F3), LV_STATE_CHECKED);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_event_cb(row, track_play_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)track);

    lv_obj_t *tile = lv_obj_create(row);
    lv_obj_remove_style_all(tile);
    lv_obj_clear_flag(tile, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(tile, 36, 32);
    lv_obj_set_style_text_color(tile, lv_color_hex(0x69788B), 0);
    lv_obj_t *symbol = lv_label_create(tile);
    lv_label_set_text_fmt(symbol, "%02u", track + 1U);
    lv_obj_center(symbol);

    lv_obj_t *info = lv_obj_create(row);
    lv_obj_remove_style_all(info);
    lv_obj_clear_flag(info, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(info, 0, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_flex_flow(info, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *title = lv_label_create(info);
    lv_obj_set_width(title, lv_pct(100));
    // 歌名单行显示，当前曲目滚动时仍保留完整文件名和扩展名。
    lv_obj_set_height(title, lv_font_get_line_height(&ui_font_chinese_24_4));
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    /* 保留斜体字形左侧笔画。 */
    lv_label_set_text_fmt(title, " %s", name);
    lv_obj_t *detail = lv_label_create(row);
    lv_obj_set_width(detail, 60);
    lv_obj_set_style_text_font(detail, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(detail, lv_color_hex(0x69788B), 0);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_bg_color(detail, lv_color_hex(0xF0F4F8), 0);
    lv_obj_set_style_bg_opa(detail, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(detail, 5, 0);
    lv_obj_set_style_pad_ver(detail, 2, 0);
    lv_label_set_long_mode(detail, LV_LABEL_LONG_CLIP);
    char format_text[8];
    unsigned i = 0;
    for (; format[i] && i + 1U < sizeof(format_text); i++)
        format_text[i] = format[i] >= 'a' && format[i] <= 'z' ? format[i] - 'a' + 'A' : format[i];
    format_text[i] = '\0';
    lv_label_set_text(detail, format_text);

    // 选中竖条脱离行布局，避免显示状态改变时挤动歌名。
    lv_obj_t *accent = lv_obj_create(row);
    lv_obj_remove_style_all(accent);
    lv_obj_add_flag(accent, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(accent, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(accent, 3, 24);
    lv_obj_set_style_radius(accent, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(accent, lv_color_hex(0x2196F3), 0);
    lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
    lv_obj_align(accent, LV_ALIGN_LEFT_MID, -8, 0);
}

static unsigned list_page_count(unsigned track_count)
{
    return (track_count + MUSIC_LIST_PAGE_SIZE - 1U) / MUSIC_LIST_PAGE_SIZE;
}

static void list_page_cb(lv_event_t *event)
{
    bool next = (bool)(uintptr_t)lv_event_get_user_data(event);
    music_snapshot_t snapshot;
    music_service_snapshot(&snapshot);
    unsigned pages = list_page_count(snapshot.count);
    if (next && ui.list_page + 1U < pages) ui.list_page++;
    else if (!next && ui.list_page > 0U) ui.list_page--;
    else return;
    ui.rendered_page = UINT16_MAX;
}

static lv_obj_t *list_page_button(lv_obj_t *parent, const char *symbol, bool next)
{
    lv_obj_t *obj = lv_btn_create(parent);
    lv_obj_set_size(obj, 32, 32);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0xF3F7FD), 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x2196F3), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(obj, lv_color_hex(0x3C5875), 0);
    lv_obj_set_style_text_color(obj, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(obj, LV_OPA_40, LV_STATE_DISABLED);
    lv_obj_set_style_text_color(obj, lv_color_hex(0xA5AFBC), LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0xEDF1F5), LV_STATE_DISABLED);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_add_event_cb(obj, list_page_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)next);
    lv_obj_t *label = lv_label_create(obj);
    lv_label_set_text(label, symbol);
    lv_obj_center(label);
    return obj;
}

/* 仅在有可定位文件且滑条能表示有效目标秒数时允许拖动。 */
static bool progress_can_seek(const music_snapshot_t *snapshot)
{
    return snapshot->seekable && snapshot->duration_seconds > 1U &&
           (snapshot->state == MUSIC_PLAYING || snapshot->state == MUSIC_PAUSED);
}

/* 将千分比四舍五入到整秒，最大值限制在 @duration 前一秒。 */
static uint32_t progress_target(uint32_t duration)
{
    uint32_t seconds = (uint32_t)(((uint64_t)lv_slider_get_value(ui.progress) * duration + 500U) / 1000U);
    return seconds < duration ? seconds : duration - 1U;
}

/**
 * progress_cb() - 预览、取消或提交播放定位
 * @event: 进度滑条的按下、松手或按压丢失事件
 *
 * 按下时保存曲目会话和时长。松手后仅对同一会话提交定位，
 * 按压丢失时丢弃预览。
 *
 * Context: LVGL UI 任务，不等待定位完成。
 */
static void progress_cb(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESS_LOST)
    {
        ui.drag_duration = 0;
        return;
    }
    music_snapshot_t snapshot;
    music_service_snapshot(&snapshot);
    if (code == LV_EVENT_PRESSED)
    {
        ui.drag_playback_id = snapshot.playback_id;
        ui.drag_duration = progress_can_seek(&snapshot) ? snapshot.duration_seconds : 0;
    }
    else if (code == LV_EVENT_RELEASED)
    {
        if (ui.drag_duration && progress_can_seek(&snapshot) && ui.drag_playback_id == snapshot.playback_id)
        {
            uint32_t seconds = progress_target(ui.drag_duration);
            if (seconds != snapshot.seconds)
                ui.request_failed = !music_service_seek(ui.drag_playback_id, seconds);
        }
        ui.drag_duration = 0;
    }
}

static void refresh_cb(lv_timer_t *timer)
{
    (void)timer;
    music_snapshot_t snapshot;
    music_service_snapshot(&snapshot);
    audio_spectrum_snapshot(&ui.spectrum);
    spectrum_update_main_levels(snapshot.state == MUSIC_PLAYING);
    spectrum_update_peak_hold(snapshot.state == MUSIC_PLAYING, snapshot.playback_id);
    spectrum_update_waterfall(snapshot.state == MUSIC_PLAYING, snapshot.playback_id);
    /* 官方Demo让封面随低频缩放，当前图标最大放大约20%，保持在唱片中心内。 */
    lv_img_set_zoom(ui.cover, LV_IMG_ZOOM_NONE + ui.spectrum_main[0] / 2U);
    if (snapshot.state == MUSIC_PLAYING)
    {
        ui.rotation = (ui.rotation + 8U) % 3600U;
        lv_img_set_angle(ui.cover, ui.rotation);
    }
    lv_obj_invalidate(ui.disc);
    const char *title = snapshot.title[0] ? snapshot.title : "选择喜欢的音乐";
    /* 斜体拉丁字形可能带负左边距，前导空格避免首字母笔画被标签边界裁剪。 */
    if (strcmp(lv_label_get_text(ui.title) + 1, title) != 0)
        lv_label_set_text_fmt(ui.title, " %s", title);
    /* 顶栏保留固定提示区域，错误出现时不挤压播放列表。 */
    bool show_error = ui.request_failed || snapshot.state == MUSIC_ERROR ||
                      strstr(snapshot.message, "失败") != NULL;
    if (show_error)
    {
        const char *status = ui.request_failed ? "请求繁忙，请重试" : snapshot.message;
        if (strcmp(lv_label_get_text(ui.status), status) != 0) lv_label_set_text(ui.status, status);
    }
    else if (lv_label_get_text(ui.status)[0]) lv_label_set_text(ui.status, "");
    bool seekable = progress_can_seek(&snapshot);
    if (seekable) lv_obj_clear_state(ui.progress, LV_STATE_DISABLED);
    else lv_obj_add_state(ui.progress, LV_STATE_DISABLED);
    if (!seekable || ui.drag_playback_id != snapshot.playback_id) ui.drag_duration = 0;
    uint32_t elapsed = ui.drag_duration ? progress_target(ui.drag_duration) : snapshot.seconds;
    lv_label_set_text_fmt(ui.time, "%02lu:%02lu",
                         (unsigned long)(elapsed / 60), (unsigned long)(elapsed % 60));
    if (snapshot.duration_seconds)
        lv_label_set_text_fmt(ui.duration, "%s%02lu:%02lu", snapshot.duration_estimated ? "~" : "",
                             (unsigned long)(snapshot.duration_seconds / 60),
                             (unsigned long)(snapshot.duration_seconds % 60));
    else lv_label_set_text(ui.duration, "--:--");
    uint32_t progress = snapshot.duration_seconds ?
        (uint32_t)((uint64_t)snapshot.seconds * 1000U / snapshot.duration_seconds) : 0;
    /* 拖动期间由触控更新滑条，快照只在退出预览后恢复同步。 */
    if (!ui.drag_duration)
        lv_slider_set_value(ui.progress, progress > 1000U ? 1000 : (int32_t)progress, LV_ANIM_OFF);
    lv_label_set_text(ui.play_text, snapshot.state == MUSIC_PLAYING ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    if (ui.mode != snapshot.mode % 3)
    {
        ui.mode = snapshot.mode % 3;
        lv_obj_set_style_bg_img_src(ui.mode_icon, mode_image_get(ui.mode), 0);
    }
    if (ui.volume == NULL || !lv_obj_has_state(ui.volume, LV_STATE_PRESSED))
    {
        volume_update_widgets(snapshot.volume);
    }
    if (snapshot.state == MUSIC_SCANNING) lv_label_set_text(ui.track_count, "扫描中…");
    else lv_label_set_text_fmt(ui.track_count, "共 %u 首", snapshot.count);
    const char *source = snapshot.state == MUSIC_PLAYING ? "正在播放" :
                         snapshot.state == MUSIC_PAUSED ? "已暂停" : "本地音乐";
    if (strcmp(lv_label_get_text(ui.source), source) != 0) lv_label_set_text(ui.source, source);
    lv_color_t source_color = snapshot.state == MUSIC_PLAYING ? lv_color_hex(0x7E57C2) :
                              snapshot.state == MUSIC_PAUSED ? lv_color_hex(0x69788B) :
                                                               lv_color_hex(0x2767B2);
    lv_color_t source_bg = snapshot.state == MUSIC_PLAYING ? lv_color_hex(0xF1ECFA) :
                           snapshot.state == MUSIC_PAUSED ? lv_color_hex(0xEDF1F6) :
                                                            lv_color_hex(0xEAF3FE);
    lv_obj_set_style_text_color(ui.source_pill, source_color, 0);
    lv_obj_set_style_bg_color(ui.source_pill, source_bg, 0);
    lv_obj_set_style_bg_color(ui.source_dot, source_color, 0);
    bool has_current = snapshot.title[0] != '\0';
    bool track_changed = has_current && (!ui.list_has_current || ui.list_track != snapshot.track);
    bool version_changed = snapshot.playlist_version != ui.list_version;
    bool follow_track = track_changed && !lv_obj_is_scrolling(ui.list);
    unsigned pages = list_page_count(snapshot.count);
    if (version_changed) ui.list_page = 0;
    if (follow_track) ui.list_page = snapshot.track / MUSIC_LIST_PAGE_SIZE;
    if (pages == 0U) ui.list_page = 0;
    else if (ui.list_page >= pages) ui.list_page = pages - 1U;
    lv_label_set_text_fmt(ui.list_page_text, "%u/%u", pages ? ui.list_page + 1U : 0U, pages);
    if (ui.list_page == 0U) lv_obj_add_state(ui.list_previous, LV_STATE_DISABLED);
    else lv_obj_clear_state(ui.list_previous, LV_STATE_DISABLED);
    if (pages == 0U || ui.list_page + 1U >= pages) lv_obj_add_state(ui.list_next, LV_STATE_DISABLED);
    else lv_obj_clear_state(ui.list_next, LV_STATE_DISABLED);
    bool rebuilt = snapshot.state != MUSIC_SCANNING &&
                   (version_changed || ui.list_page != ui.rendered_page);
    if (rebuilt)
    {
        lv_obj_clean(ui.list);
        unsigned first = ui.list_page * MUSIC_LIST_PAGE_SIZE;
        unsigned end = first + MUSIC_LIST_PAGE_SIZE;
        if (end > snapshot.count) end = snapshot.count;
        for (unsigned i = first; i < end; i++)
        {
            char name[MUSIC_NAME_CAP];
            if (!music_service_track_name(i, name, sizeof(name))) continue;
            track_row_create(i, name);
        }
        ui.list_version = snapshot.playlist_version;
        ui.rendered_page = ui.list_page;
        lv_obj_scroll_to_y(ui.list, 0, LV_ANIM_OFF);
    }
    if (rebuilt || track_changed || ui.list_has_current != has_current || ui.list_state != snapshot.state)
    {
        for (unsigned i = 0; i < lv_obj_get_child_cnt(ui.list); i++)
        {
            lv_obj_t *entry = lv_obj_get_child(ui.list, i);
            unsigned track = (unsigned)(uintptr_t)lv_obj_get_user_data(entry);
            char name[MUSIC_NAME_CAP];
            if (!music_service_track_name(track, name, sizeof(name))) continue;
            bool current = has_current && track == snapshot.track;
            lv_obj_t *symbol = lv_obj_get_child(lv_obj_get_child(entry, 0), 0);
            lv_obj_t *info = lv_obj_get_child(entry, 1);
            lv_obj_t *title = lv_obj_get_child(info, 0);
            lv_obj_t *accent = lv_obj_get_child(entry, 3);
            if (current)
            {
                lv_obj_add_state(entry, LV_STATE_CHECKED);
                lv_obj_clear_flag(accent, LV_OBJ_FLAG_HIDDEN);
            }
            else
            {
                lv_obj_clear_state(entry, LV_STATE_CHECKED);
                lv_obj_add_flag(accent, LV_OBJ_FLAG_HIDDEN);
            }
            if (current && snapshot.state == MUSIC_PLAYING)
            {
                lv_label_set_text(symbol, LV_SYMBOL_PLAY);
            }
            else if (current && snapshot.state == MUSIC_PAUSED)
            {
                lv_label_set_text(symbol, LV_SYMBOL_PAUSE);
            }
            else lv_label_set_text_fmt(symbol, "%02u", track + 1U);
            lv_obj_set_style_text_color(lv_obj_get_parent(symbol),
                lv_color_hex(current ? 0x2196F3 : 0x69788B), 0);
            lv_obj_center(symbol);
            lv_label_set_long_mode(title, current ? LV_LABEL_LONG_SCROLL_CIRCULAR : LV_LABEL_LONG_DOT);
            if (current && follow_track) lv_obj_scroll_to_view(entry, LV_ANIM_OFF);
        }
    }
    ui.list_track = snapshot.track;
    ui.list_state = snapshot.state;
    ui.list_has_current = has_current;
    if (lv_obj_get_child_cnt(ui.list) == 0)
    {
        lv_label_set_text(ui.list_empty, snapshot.state == MUSIC_SCANNING ? "正在扫描音乐…" : "暂无音乐");
        lv_obj_clear_flag(ui.list_empty, LV_OBJ_FLAG_HIDDEN);
    }
    else lv_obj_add_flag(ui.list_empty, LV_OBJ_FLAG_HIDDEN);
}

/* 以原生圆形对象绘制默认唱片，返回对象供频谱模式切换显隐。 */
static lv_obj_t *create_record(lv_obj_t *parent)
{
    lv_obj_t *record = panel(parent);
    lv_obj_set_size(record, 132, 132);
    lv_obj_center(record);
    lv_obj_set_style_radius(record, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(record, lv_color_hex(0x243247), 0);
    lv_obj_set_style_border_width(record, 0, 0);
    lv_obj_set_style_shadow_width(record, 12, 0);
    lv_obj_set_style_shadow_opa(record, LV_OPA_20, 0);
    for (unsigned i = 0; i < 4; i++)
    {
        lv_obj_t *ring = lv_obj_create(record);
        lv_obj_remove_style_all(ring);
        lv_obj_set_size(ring, 120 - i * 12, 120 - i * 12);
        lv_obj_center(ring);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(ring, 1, 0);
        lv_obj_set_style_border_color(ring, lv_color_hex(0x3B4A60), 0);
    }
    lv_obj_t *center = panel(record);
    lv_obj_set_size(center, 64, 64);
    lv_obj_center(center);
    lv_obj_set_style_radius(center, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(center, lv_color_hex(0xE6F0FF), 0);
    lv_obj_set_style_border_width(center, 0, 0);
    ui.cover = lv_img_create(center);
    lv_img_set_src(ui.cover, &ui_img_icon_music);
    lv_obj_center(ui.cover);
    return record;
}

void ui_music_create(lv_obj_t *parent)
{
    if (ui.root != NULL) return;
    ui.root = panel(parent);
    lv_obj_set_size(ui.root, lv_pct(100), lv_pct(92));
    lv_obj_set_y(ui.root, lv_pct(8));
    lv_obj_set_style_border_width(ui.root, 0, 0);
    lv_obj_set_style_radius(ui.root, 0, 0);
    lv_obj_set_style_bg_color(ui.root, lv_color_hex(0xF5F7FA), 0);
    lv_obj_set_style_text_font(ui.root, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_text_color(ui.root, lv_color_hex(0x243247), 0);
    lv_obj_set_flex_flow(ui.root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(ui.root, 8, 0);
    lv_obj_add_event_cb(ui.root, deleted_cb, LV_EVENT_DELETE, NULL);
    lv_obj_t *header = panel(ui.root);
    lv_obj_remove_style_all(header);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(header, lv_pct(100), 42);
    lv_obj_set_style_pad_left(header, 10, 0);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(header, 8, 0);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *title = lv_label_create(header);
    lv_label_set_text(title, "音乐播放器");
    lv_obj_set_style_text_color(title, lv_palette_main(LV_PALETTE_PINK), 0);
    ui.status = lv_label_create(header);
    lv_obj_set_width(ui.status, 0);
    lv_obj_set_flex_grow(ui.status, 1);
    lv_label_set_long_mode(ui.status, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_color(ui.status, lv_color_hex(0xD65A6A), 0);
    lv_label_set_text(ui.status, "");
    lv_obj_t *home = lv_btn_create(header);
    lv_obj_remove_style_all(home);
    lv_obj_set_size(home, 112, 38);
    lv_obj_set_style_pad_all(home, 3, 0);
    lv_obj_set_style_bg_color(home, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(home, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(home, lv_color_hex(0x243247), 0);
    lv_obj_set_style_text_font(home, &ui_font_chinese_24_4, 0);
    lv_obj_set_style_radius(home, 6, 0);
    lv_obj_set_style_border_width(home, 1, 0);
    lv_obj_set_style_border_color(home, lv_color_hex(0xE4EAF1), 0);
    lv_obj_set_style_bg_color(home, lv_color_hex(0xF44336), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(home, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_add_event_cb(home, home_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *home_text = lv_label_create(home);
    lv_label_set_text(home_text, "返回主页"); lv_obj_center(home_text);
    lv_obj_t *body = panel(ui.root);
    lv_obj_set_width(body, lv_pct(100)); lv_obj_set_flex_grow(body, 1);
    lv_obj_set_style_pad_all(body, 0, 0); lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(body, 10, 0);
    lv_obj_t *player = panel(body);
    lv_obj_set_size(player, lv_pct(62), lv_pct(100));
    lv_obj_set_style_pad_all(player, 12, 0);
    /* 唱片、播放控制、时间进度固定分区；音量通过控制栏弹层设置。 */
    static const lv_coord_t cols[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t rows[] = {LV_GRID_FR(1), 68, 34, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(player, cols, rows);
    lv_obj_set_style_pad_row(player, 7, 0);
    lv_obj_t *stage = panel(player);
    lv_obj_set_grid_cell(stage, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_set_style_bg_color(stage, lv_color_hex(0xF3F7FD), 0);
    lv_obj_set_style_border_width(stage, 0, 0);
    lv_obj_set_style_pad_all(stage, 0, 0);
    ui.disc = lv_obj_create(player);
    lv_obj_remove_style_all(ui.disc);
    /* 唱片舞台是浮动子对象，不参与Grid分配；环形频谱只读取真实FFT快照。 */
    lv_obj_set_parent(ui.disc, stage);
    lv_obj_set_size(ui.disc, 194, 194);
    lv_obj_align(ui.disc, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_add_event_cb(ui.disc, spectrum_draw, LV_EVENT_DRAW_MAIN_END, NULL);
    ui.record = create_record(ui.disc);
    lv_obj_t *info = lv_obj_create(stage);
    lv_obj_remove_style_all(info);
    lv_obj_set_size(info, lv_pct(54), 160);
    lv_obj_align(info, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_flex_flow(info, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(info, 11, 0);
    lv_obj_set_flex_align(info, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ui.source_pill = lv_obj_create(info);
    lv_obj_remove_style_all(ui.source_pill);
    lv_obj_clear_flag(ui.source_pill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(ui.source_pill, 124, 30);
    lv_obj_set_style_radius(ui.source_pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(ui.source_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(ui.source_pill, lv_color_hex(0xEAF3FE), 0);
    lv_obj_set_style_translate_y(ui.source_pill, -12, 0);
    lv_obj_set_style_pad_hor(ui.source_pill, 10, 0);
    lv_obj_set_style_pad_column(ui.source_pill, 7, 0);
    lv_obj_set_flex_flow(ui.source_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ui.source_pill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui.source_dot = lv_obj_create(ui.source_pill);
    lv_obj_remove_style_all(ui.source_dot);
    lv_obj_set_size(ui.source_dot, 8, 8);
    lv_obj_set_style_radius(ui.source_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(ui.source_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(ui.source_dot, lv_color_hex(0x2767B2), 0);
    ui.source = lv_label_create(ui.source_pill);
    lv_label_set_text(ui.source, "本地音乐");
    ui.title = lv_label_create(player);
    lv_obj_set_parent(ui.title, info);
    lv_obj_set_width(ui.title, lv_pct(100));
    lv_label_set_long_mode(ui.title, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_label_set_text(ui.title, " ");
    lv_obj_set_style_text_color(ui.title, lv_color_hex(0x243247), 0);
    lv_obj_t *spectrum_view = lv_btn_create(info);
    lv_obj_remove_style_all(spectrum_view);
    lv_obj_set_size(spectrum_view, 112, 32);
    lv_obj_set_style_translate_y(spectrum_view, 12, 0);
    lv_obj_set_style_radius(spectrum_view, 8, 0);
    lv_obj_set_style_bg_opa(spectrum_view, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(spectrum_view, lv_color_hex(0xF7FAFF), 0);
    lv_obj_set_style_bg_color(spectrum_view, lv_color_hex(0x2196F3), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(spectrum_view, 1, 0);
    lv_obj_set_style_border_color(spectrum_view, lv_color_hex(0xD7E3F0), 0);
    lv_obj_set_style_text_color(spectrum_view, lv_color_hex(0x2767B2), 0);
    lv_obj_set_style_text_color(spectrum_view, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_add_event_cb(spectrum_view, spectrum_view_cb, LV_EVENT_CLICKED, NULL);
    ui.spectrum_view_text = lv_label_create(spectrum_view);
    lv_label_set_text(ui.spectrum_view_text, "环形频谱");
    lv_obj_align(ui.spectrum_view_text, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_t *spectrum_view_arrow = lv_label_create(spectrum_view);
    lv_label_set_text(spectrum_view_arrow, ">");
    lv_obj_align(spectrum_view_arrow, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_t *controls = lv_obj_create(player);
    lv_obj_remove_style_all(controls);
    lv_obj_set_grid_cell(controls, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_set_style_bg_opa(controls, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(controls, lv_color_hex(0xE8F2FF), 0);
    lv_obj_set_style_bg_grad_color(controls, lv_color_hex(0xF8FBFF), 0);
    lv_obj_set_style_bg_grad_dir(controls, LV_GRAD_DIR_HOR, 0);
    lv_obj_set_style_radius(controls, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(controls, 1, 0);
    lv_obj_set_style_border_color(controls, lv_color_hex(0xC8DCF3), 0);
    lv_obj_set_style_shadow_color(controls, lv_color_hex(0x7FA6CF), 0);
    lv_obj_set_style_shadow_width(controls, 8, 0);
    lv_obj_set_style_shadow_opa(controls, LV_OPA_20, 0);
    lv_obj_set_style_shadow_ofs_y(controls, 2, 0);
    lv_obj_set_style_pad_hor(controls, 8, 0);
    lv_obj_set_flex_flow(controls, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(controls, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *mode_label = playback_button(controls, "", MUSIC_MODE);
    ui.mode_icon = lv_obj_get_parent(mode_label);
    lv_obj_remove_event_cb(ui.mode_icon, command_cb);
    lv_obj_del(mode_label);
    lv_obj_set_style_bg_img_src(ui.mode_icon, mode_image_get(ui.mode), 0);
    lv_obj_set_style_bg_img_recolor(ui.mode_icon, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_set_style_bg_img_recolor_opa(ui.mode_icon, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_add_event_cb(ui.mode_icon, mode_popup_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_color(ui.mode_icon, lv_color_hex(0xE6F0FF), LV_STATE_CHECKED);
    playback_button(controls, LV_SYMBOL_PREV, MUSIC_PREVIOUS);
    ui.play_text = playback_button(controls, LV_SYMBOL_PLAY, MUSIC_TOGGLE);
    playback_button(controls, LV_SYMBOL_NEXT, MUSIC_NEXT);
    lv_obj_t *volume_label = playback_button(controls, "", MUSIC_VOLUME);
    ui.volume_button = lv_obj_get_parent(volume_label);
    /* 点击喇叭仅展开滑条，不能触发通用命令回调把音量直接设为0。 */
    lv_obj_remove_event_cb(ui.volume_button, command_cb);
    lv_obj_del(volume_label);
    lv_obj_set_style_bg_img_src(ui.volume_button, volume_image_get(ui.volume_value), 0);
    lv_obj_set_style_bg_img_recolor(ui.volume_button, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_set_style_bg_img_recolor_opa(ui.volume_button, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_add_event_cb(ui.volume_button, volume_popup_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_color(ui.volume_button, lv_color_hex(0xE6F0FF), LV_STATE_CHECKED);
    lv_obj_t *timeline = lv_obj_create(player);
    lv_obj_remove_style_all(timeline);
    lv_obj_set_grid_cell(timeline, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 2, 1);
    lv_obj_set_flex_flow(timeline, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(timeline, 10, 0);
    lv_obj_set_flex_align(timeline, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui.time = lv_label_create(timeline);
    lv_obj_set_width(ui.time, 72);
    lv_obj_set_style_text_color(ui.time, lv_color_hex(0x69788B), 0);
    ui.progress = lv_slider_create(timeline);
    lv_obj_set_size(ui.progress, 0, 6);
    lv_obj_set_flex_grow(ui.progress, 1);
    lv_slider_set_range(ui.progress, 0, 1000);
    // 剩余轨道保持不透明灰蓝色，与已播放的蓝色部分形成清晰对比。
    lv_obj_set_style_bg_color(ui.progress, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui.progress, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(ui.progress, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui.progress, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui.progress, lv_color_hex(0x2196F3), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(ui.progress, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(ui.progress, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(ui.progress, lv_color_hex(0x2196F3), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(ui.progress, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_radius(ui.progress, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    // 6px 轨道两侧各扩 4px 得到 14px 滑块，按下时扩大为 18px。
    lv_obj_set_style_pad_all(ui.progress, 4, LV_PART_KNOB);
    lv_obj_set_style_pad_all(ui.progress, 6, LV_PART_KNOB | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(ui.progress, 1, LV_PART_KNOB);
    lv_obj_set_style_border_color(ui.progress, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(ui.progress, LV_OPA_TRANSP, LV_PART_KNOB | LV_STATE_DISABLED);
    lv_obj_set_ext_click_area(ui.progress, 12);
    lv_obj_add_state(ui.progress, LV_STATE_DISABLED);
    lv_obj_add_event_cb(ui.progress, progress_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(ui.progress, progress_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(ui.progress, progress_cb, LV_EVENT_PRESS_LOST, NULL);
    ui.duration = lv_label_create(timeline);
    lv_obj_set_width(ui.duration, 84);
    lv_obj_set_style_text_align(ui.duration, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_color(ui.duration, lv_color_hex(0x69788B), 0);
    lv_obj_t *right = panel(body);
    lv_obj_set_size(right, 0, lv_pct(100)); lv_obj_set_flex_grow(right, 1);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(right, 8, 0);
    lv_obj_t *toolbar = lv_obj_create(right);
    lv_obj_remove_style_all(toolbar);
    lv_obj_set_size(toolbar, lv_pct(100), 38);
    lv_obj_set_flex_flow(toolbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(toolbar, 8, 0);
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *list_title = lv_label_create(toolbar);
    lv_label_set_text(list_title, "播放列表");
    lv_obj_set_style_text_color(list_title, lv_color_hex(0x243247), 0);
    ui.track_count = lv_label_create(toolbar);
    lv_obj_set_width(ui.track_count, 0);
    lv_obj_set_flex_grow(ui.track_count, 1);
    lv_label_set_long_mode(ui.track_count, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_letter_space(ui.track_count, -1, 0);
    lv_obj_set_style_text_color(ui.track_count, lv_color_hex(0x69788B), 0);
    lv_obj_t *scan = button(toolbar, LV_SYMBOL_REFRESH, MUSIC_SCAN);
    lv_obj_t *scan_button = lv_obj_get_parent(scan);
    lv_obj_set_size(scan_button, 34, 34);
    lv_obj_set_style_radius(scan_button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(scan_button, lv_color_hex(0xF3F7FD), 0);
    lv_obj_set_style_text_color(scan_button, lv_color_hex(0x3C5875), 0);
    lv_obj_set_style_border_width(scan_button, 1, 0);
    lv_obj_set_style_border_color(scan_button, lv_color_hex(0xE0E8F2), 0);
    lv_obj_set_style_border_color(scan_button, lv_color_hex(0x2196F3), LV_STATE_PRESSED);
    lv_obj_set_style_translate_y(scan_button, 1, LV_STATE_PRESSED);
    ui.list = lv_list_create(right);
    lv_obj_set_width(ui.list, lv_pct(100)); lv_obj_set_flex_grow(ui.list, 1);
    lv_obj_set_style_pad_all(ui.list, 0, 0);
    /* 为滚动条留出独立空隙，避免覆盖歌曲行背景。 */
    lv_obj_set_style_pad_right(ui.list, 10, 0);
    lv_obj_set_style_pad_row(ui.list, 0, 0);
    lv_obj_set_style_border_width(ui.list, 0, 0);
    lv_obj_set_style_bg_opa(ui.list, LV_OPA_TRANSP, 0);
    lv_obj_set_scroll_dir(ui.list, LV_DIR_VER);
    lv_obj_set_style_width(ui.list, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(ui.list, 1, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_top(ui.list, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_bottom(ui.list, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(ui.list, LV_RADIUS_CIRCLE, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(ui.list, lv_color_hex(0xA5AFBC), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(ui.list, LV_OPA_60, LV_PART_SCROLLBAR);
    lv_obj_set_style_border_width(ui.list, 0, LV_PART_SCROLLBAR);
    lv_obj_set_scrollbar_mode(ui.list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_t *pager = lv_obj_create(right);
    lv_obj_remove_style_all(pager);
    lv_obj_set_size(pager, lv_pct(100), 34);
    lv_obj_set_flex_flow(pager, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pager, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(pager, 10, 0);
    ui.list_previous = list_page_button(pager, LV_SYMBOL_LEFT, false);
    ui.list_page_text = lv_label_create(pager);
    lv_obj_set_width(ui.list_page_text, 48);
    lv_obj_set_style_text_align(ui.list_page_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(ui.list_page_text, lv_color_hex(0x69788B), 0);
    ui.list_next = list_page_button(pager, LV_SYMBOL_RIGHT, true);
    ui.list_empty = lv_label_create(right);
    lv_obj_add_flag(ui.list_empty, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_text_color(ui.list_empty, lv_color_hex(0x69788B), 0);
    lv_obj_center(ui.list_empty);
    ui.list_version = UINT32_MAX;
    ui.rendered_page = UINT16_MAX;
    ui.timer = lv_timer_create(refresh_cb, 33, NULL);
    music_snapshot_t snapshot;
    music_service_snapshot(&snapshot);
    if (snapshot.count == 0) (void)music_service_command(MUSIC_SCAN, 0);
    refresh_cb(ui.timer);
}
