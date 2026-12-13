#include "ui_view.h"

#include "touch_cal.h"
#include "ui_navigation.h"

#include "lvgl/lvgl.h"

#include <stdbool.h>
#include <stdint.h>

/* ================ 触摸校准页业务 ================ */

extern lv_obj_t *ui_TouchCal;

static bool s_touch_cal_completed = false; // 本次校准是否已完成

static UiTouchCalView_ProgressHandler_t s_touch_cal_progress_handler = NULL; // 进度更新回调
static UiTouchCalView_CompleteHandler_t s_touch_cal_complete_handler = NULL; // 校准完成回调

/** @brief 重置校准进度计数 */
void UiTouchCalView_ResetPage(void)
{
    s_touch_cal_completed = false;

    if (s_touch_cal_progress_handler != NULL)
    {
        s_touch_cal_progress_handler(0U);
    }
}

/** @brief 记录一个校准点并推进进度
 *  @return false 表示本次点击被忽略（未激活、已完成、坐标非法）
 */
bool UiTouchCalView_AddPoint(int32_t screen_x, int32_t screen_y, bool *completed)
{
    uint8_t progress;

    if (completed != NULL)
    {
        *completed = false;
    }

    if ((TouchCal_IsActive() == false) || (s_touch_cal_completed == true))
    {
        return false;
    }
    if ((screen_x < 0) || (screen_y < 0))
    {
        return false;
    }

    progress = TouchCal_AddPoint((uint16_t)screen_x, (uint16_t)screen_y);

    if (s_touch_cal_progress_handler != NULL)
    {
        s_touch_cal_progress_handler(progress);
    }

    if (progress < TOUCH_CAL_TAP_COUNT)
    {
        return true;
    }

    s_touch_cal_completed = true;

    if (completed != NULL)
    {
        *completed = true;
    }

    return true;
}

/** @brief 开始一次新校准；只清空累加状态，不擦除旧 EEPROM 参数 */
bool UiTouchCalView_Start(void)
{
    if (TouchCal_IsActive() == true)
    {
        return false;
    }

    TouchCal_Begin();
    UiTouchCalView_ResetPage();
    UiNavigation_GoTo(UI_PAGE_TOUCH_CALIBRATION);

    if (ui_TouchCal == NULL)
    {
        TouchCal_End();
        return false;
    }

    return true;
}

/** @brief 页面销毁前结束校准并清理状态 */
void UiTouchCalView_Deinit(void)
{
    TouchCal_End();
    s_touch_cal_completed = false;
}

/** @brief 注册校准完成后的返回动作 */
void UiTouchCalView_SetCompleteHandler(UiTouchCalView_CompleteHandler_t handler)
{
    s_touch_cal_complete_handler = handler;
}

/** @brief 注册进度更新回调 */
void UiTouchCalView_SetProgressHandler(UiTouchCalView_ProgressHandler_t handler)
{
    s_touch_cal_progress_handler = handler;
}

/** @brief 供 ui_TouchCal.c 在完成延时后调用，执行返回动作 */
void UiTouchCalView_NotifyComplete(void)
{
    s_touch_cal_completed = false;
    TouchCal_End();

    if (s_touch_cal_complete_handler != NULL)
    {
        s_touch_cal_complete_handler();
    }
}
