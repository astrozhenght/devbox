#ifndef UI_QUICK_PANEL_H
#define UI_QUICK_PANEL_H

#include "lvgl.h"

void ui_quick_panel_create(lv_obj_t *parent);
bool ui_quick_panel_drag_begin(lv_obj_t *parent);
void ui_quick_panel_drag_update(lv_coord_t distance);
void ui_quick_panel_drag_end(void);

#endif
