#include "app_tasks.h"
#include "ui_task.h"
#include "wifi_task.h"
#include "wifi_service_port.h"
#include "file_task.h"
#include "dap_task.h"
#include "pc_monitor_task.h"
#include "music_service.h"
#include "config_task.h"
#include "environment_task.h"

bool app_tasks_create(void)
{
    if (!music_service_create()) return false;
    if (!file_task_create())
    {
        return false;
    }

    if (!dap_task_create())
    {
        return false;
    }

    if (!pc_monitor_task_create())
    {
        return false;
    }

    // 创建队列
    if (!wifi_service_create_command_queue() ||
        !wifi_service_create_message_queue())
    {
        return false;
    }

    if (!environment_task_create()) return false;
    if (!config_task_create()) return false;

    if (!ui_task_create())
    {
        return false;
    }

    if (!wifi_task_create())
    {
        return false;
    }

    return true;
}
