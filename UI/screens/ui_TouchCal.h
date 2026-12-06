#ifndef __UI_TOUCHCAL_H__
#define __UI_TOUCHCAL_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include "lvgl/lvgl.h"

    extern lv_obj_t *ui_TouchCal;
    extern lv_obj_t *ui_TouchCalInstructionLabel;
    extern lv_obj_t *ui_TouchCalTargetBox;
    extern lv_obj_t *ui_TouchCalRedDot;
    extern lv_obj_t *ui_TouchCalProgressLabel;

    extern void ui_event_TouchCalClicked(lv_event_t *e);

    void ui_TouchCal_screen_init(void);
    void ui_TouchCal_screen_destroy(void);

#ifdef __cplusplus
}
#endif

#endif /* __UI_TOUCHCAL_H__ */
