#include "ui_touchcal_view.h"

#include "app_touchcal.h"
#include "ui_navigation.h"

#include "lvgl/lvgl.h"
#include "screens/ui_TouchCal.h"

#include <stdint.h>

#define UI_TOUCH_CAL_RETURN_DELAY_MS 300U // 校准完成后停留时间，让用户看到 5/5

static lv_timer_t *s_return_timer = NULL; // 校准完成后返回上一页的定时器

/* ================ 进度与返回 ================ */

/** @brief 刷新进度文本 */
static void UiTouchCalView_UpdateProgress(uint8_t progress)
{
    lv_label_set_text_fmt(ui_TouchCalProgressLabel, "%u/%u",
                          (unsigned)progress, (unsigned)TOUCH_CAL_TAP_COUNT);
}

/** @brief 完成后的返回动作 */
static void UiTouchCalView_Return(void)
{
    TouchCal_End();
    UiNavigation_Back();
}

/** @brief 定时器回调：清理定时器并执行返回 */
static void UiTouchCalView_ReturnTimer(lv_timer_t *timer)
{
    s_return_timer = NULL;
    lv_timer_del(timer);
    UiTouchCalView_Return();
}

/** @brief 集满 5 点后延时返回，让用户看到 5/5 的进度 */
static void UiTouchCalView_StartReturnTimer(void)
{
    s_return_timer = lv_timer_create(UiTouchCalView_ReturnTimer, UI_TOUCH_CAL_RETURN_DELAY_MS, NULL);
    if (s_return_timer == NULL)
    {
        /* 定时器创建失败时立即返回，避免停在 5/5 无法退出 */
        UiTouchCalView_Return();
    }
}

/* ================ 页面加载与点击 ================ */

/** @brief 进入校准页时按校准区域配置目标框并重置进度显示 */
void UiTouchCalView_Load(void)
{
    lv_obj_set_size(ui_TouchCalTargetBox,
                    (lv_coord_t)(TOUCH_CAL_TARGET_HALF_SIZE * 2U),
                    (lv_coord_t)(TOUCH_CAL_TARGET_HALF_SIZE * 2U));
    UiTouchCalView_UpdateProgress(0U);
}

/** @brief 处理校准页的一次点击 */
void UiTouchCalView_OnClick(void)
{
    lv_indev_t *indev = lv_indev_get_act();
    lv_point_t point;
    uint8_t progress;

    if (indev == NULL)
    {
        return;
    }

    lv_indev_get_point(indev, &point);
    progress = TouchCal_AddPoint((int32_t)point.x, (int32_t)point.y);
    UiTouchCalView_UpdateProgress(progress);

    if ((progress == TOUCH_CAL_TAP_COUNT) && (s_return_timer == NULL))
    {
        UiTouchCalView_StartReturnTimer();
    }
}

/* ================ 校准启停与销毁 ================ */

/** @brief 开始一次新校准；只清空累加状态，不擦除旧 EEPROM 参数 */
bool UiTouchCalView_Start(void)
{
    if (TouchCal_IsActive() == true)
    {
        return false;
    }

    TouchCal_Begin();
    if (UiNavigation_GoTo(UI_PAGE_TOUCH_CALIBRATION) == false)
    {
        TouchCal_End();
        return false;
    }

    return true;
}

/** @brief 页面销毁前结束校准并清理状态 */
void UiTouchCalView_Deinit(void)
{
    if (s_return_timer != NULL)
    {
        lv_timer_del(s_return_timer);
        s_return_timer = NULL;
    }

    TouchCal_End();
}
