#ifndef SHORTCUT_SERVICE_H
#define SHORTCUT_SERVICE_H

#include <stdbool.h>

typedef enum
{
    SHORTCUT_RUN,
    SHORTCUT_DEBUG,
    SHORTCUT_BUILD,
    SHORTCUT_DOWNLOAD,
    SHORTCUT_LOCK,
    SHORTCUT_CLIPBOARD,
    SHORTCUT_TASK_MANAGER,
    SHORTCUT_SHOW_DESKTOP,
    SHORTCUT_PLAY_PAUSE,
    SHORTCUT_MUTE,
    SHORTCUT_VOLUME_DOWN,
    SHORTCUT_VOLUME_UP,
    SHORTCUT_ACTION_COUNT
} shortcut_action_t;

typedef enum
{
    SHORTCUT_QUEUED,
    SHORTCUT_UNAVAILABLE,
    SHORTCUT_BUSY
} shortcut_result_t;

bool shortcut_service_ready(void);
shortcut_result_t shortcut_service_send(shortcut_action_t action);
void shortcut_service_cancel_pending(void);

#endif
