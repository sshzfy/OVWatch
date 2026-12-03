#ifndef __UI_TOUCHCAL_H__
#define __UI_TOUCHCAL_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include "lvgl/lvgl.h"

#include <stdbool.h>

    extern lv_obj_t *ui_TouchCal;

    void UiTouchCal_screen_init(void);
    void UiTouchCal_screen_destroy(void);
    bool UiTouchCal_Start(void);

#ifdef __cplusplus
}
#endif

#endif /* __UI_TOUCHCAL_H__ */
