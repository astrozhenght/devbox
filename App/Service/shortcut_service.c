#include "shortcut_service.h"

#include "usbd_shortcut_hid.h"

enum
{
    LEFT_CTRL = 1U,
    LEFT_SHIFT = 2U,
    LEFT_GUI = 8U
};

// 键盘和媒体键使用 USB HID Usage 编码，组合键的修饰位单独发送。
static const struct
{
    uint8_t modifiers;
    uint8_t key;
    uint16_t consumer_usage;
} shortcuts[SHORTCUT_ACTION_COUNT] =
{
    [SHORTCUT_RUN]          = {0, 0x3E, 0}, // F5
    [SHORTCUT_DEBUG]        = {LEFT_CTRL, 0x3E, 0},
    [SHORTCUT_BUILD]        = {0, 0x40, 0}, // F7
    [SHORTCUT_DOWNLOAD]     = {0, 0x41, 0}, // F8
    [SHORTCUT_LOCK]         = {LEFT_GUI, 0x0F, 0}, // Win+L
    [SHORTCUT_CLIPBOARD]    = {LEFT_GUI, 0x19, 0}, // Win+V
    [SHORTCUT_TASK_MANAGER] = {LEFT_CTRL | LEFT_SHIFT, 0x29, 0}, // Ctrl+Shift+Esc
    [SHORTCUT_SHOW_DESKTOP] = {LEFT_GUI, 0x07, 0}, // Win+D
    [SHORTCUT_PLAY_PAUSE]   = {0, 0, 0xCD},
    [SHORTCUT_MUTE]         = {0, 0, 0xE2},
    [SHORTCUT_VOLUME_DOWN]  = {0, 0, 0xEA},
    [SHORTCUT_VOLUME_UP]    = {0, 0, 0xE9}
};

bool shortcut_service_ready(void)
{
    return usbd_shortcut_hid_ready();
}

shortcut_result_t shortcut_service_send(shortcut_action_t action)
{
    if ((unsigned int)action >= SHORTCUT_ACTION_COUNT)
    {
        return SHORTCUT_UNAVAILABLE;
    }

    switch (usbd_shortcut_hid_submit(shortcuts[action].modifiers,
                                    shortcuts[action].key,
                                    shortcuts[action].consumer_usage))
    {
        case USBD_SHORTCUT_SENT: return SHORTCUT_QUEUED;
        case USBD_SHORTCUT_BUSY: return SHORTCUT_BUSY;
        default:                 return SHORTCUT_UNAVAILABLE;
    }
}

void shortcut_service_cancel_pending(void)
{
    usbd_shortcut_hid_cancel_pending();
}
