#ifndef UI_CLOCK_H
#define UI_CLOCK_H

#include "lvgl.h"

// 仅在 LVGL 任务调用，重复打开会将已有页面移到最前。
void ui_clock_create(lv_obj_t *parent);

#endif
