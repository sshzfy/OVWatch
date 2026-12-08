#include "ui_TouchCal.h"

#include "touch.h"
#include "touch_cal.h"
#include "ui.h"
#include "ui_navigation.h"
#include "ui_view.h"

#define UI_TOUCH_CAL_RETURN_DELAY_MS 300U // 校准完成后停留时间，让用户看到 5/5

lv_obj_t *ui_TouchCal = NULL;
lv_obj_t *ui_TouchCalInstructionLabel = NULL;
lv_obj_t *ui_TouchCalTargetBox = NULL;
lv_obj_t *ui_TouchCalRedDot = NULL;
lv_obj_t *ui_TouchCalProgressLabel = NULL;

static lv_timer_t *s_return_timer = NULL; // 校准完成后返回上一页的定时器

/** @brief 业务层进度回调：刷新 x/5 文本 */
static void UiTouchCal_ProgressHandler(uint8_t progress)
{
    if (ui_TouchCalProgressLabel != NULL)
    {
        lv_label_set_text_fmt(ui_TouchCalProgressLabel, "%u/%u",
                              (unsigned)progress, (unsigned)TOUCH_CAL_TAP_COUNT);
    }
}

/** @brief 业务层完成回调：延时后返回上一页 */
static void UiTouchCal_ReturnHandler(void)
{
    UiNavigation_Back();
}

/** @brief 定时器回调：交回业务层执行收尾并触发返回 */
static void UiTouchCal_ReturnTimer(lv_timer_t *timer)
{
    s_return_timer = NULL;
    lv_timer_del(timer);
    UiTouchCalView_NotifyComplete();
}

/** @brief 集满 5 点后延时返回，让用户看到 5/5 的进度 */
static void UiTouchCal_StartReturnTimer(void)
{
    if (s_return_timer != NULL)
    {
        lv_timer_del(s_return_timer);
        s_return_timer = NULL;
    }

    s_return_timer = lv_timer_create(UiTouchCal_ReturnTimer, UI_TOUCH_CAL_RETURN_DELAY_MS, NULL);
    if (s_return_timer == NULL)
    {
        /* 定时器创建失败时立即返回，避免停在 5/5 无法退出 */
        UiTouchCalView_NotifyComplete();
    }
}

// event funtions
void ui_event_TouchCalClicked(lv_event_t *e)
{
    lv_indev_t *indev;
    lv_point_t point;
    bool completed = false;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED)
    {
        return;
    }

    indev = lv_event_get_indev(e);
    if (indev == NULL)
    {
        return;
    }

    lv_indev_get_point(indev, &point);
    if (UiTouchCalView_AddPoint((int32_t)point.x, (int32_t)point.y, &completed) == false)
    {
        return;
    }

    if (completed == true)
    {
        UiTouchCal_StartReturnTimer();
    }
}

// build funtions

void ui_TouchCal_screen_init(void)
{
    if (ui_TouchCal != NULL)
    {
        return;
    }

    ui_TouchCal = lv_obj_create(NULL);
    lv_obj_clear_flag(ui_TouchCal, LV_OBJ_FLAG_SCROLLABLE); /// Flags
    lv_obj_add_flag(ui_TouchCal, LV_OBJ_FLAG_CLICKABLE);    /// Flags
    lv_obj_set_style_bg_color(ui_TouchCal, lv_color_hex(0x000000), 0U);
    lv_obj_set_style_bg_opa(ui_TouchCal, LV_OPA_COVER, 0U);
    lv_obj_set_style_border_width(ui_TouchCal, 0, 0U);

    ui_TouchCalInstructionLabel = lv_label_create(ui_TouchCal);
    lv_obj_set_width(ui_TouchCalInstructionLabel, 220);
    lv_label_set_text(ui_TouchCalInstructionLabel, "点击红点区域5次");
    lv_obj_set_style_text_align(ui_TouchCalInstructionLabel, LV_TEXT_ALIGN_CENTER, 0U);
    lv_obj_align(ui_TouchCalInstructionLabel, LV_ALIGN_TOP_MID, 0, 38);
    lv_obj_set_style_text_color(ui_TouchCalInstructionLabel, lv_color_hex(0xFFFFFF), 0U);
    lv_obj_set_style_text_font(ui_TouchCalInstructionLabel, &ui_font_Cn16, 0U);
    lv_obj_clear_flag(ui_TouchCalInstructionLabel, LV_OBJ_FLAG_CLICKABLE); /// Flags

    ui_TouchCalTargetBox = lv_obj_create(ui_TouchCal);
    lv_obj_set_size(ui_TouchCalTargetBox, TOUCH_CAL_TARGET_HALF_SIZE * 2U, TOUCH_CAL_TARGET_HALF_SIZE * 2U);
    lv_obj_align(ui_TouchCalTargetBox, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(ui_TouchCalTargetBox, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE); /// Flags
    lv_obj_set_style_bg_opa(ui_TouchCalTargetBox, LV_OPA_TRANSP, 0U);
    lv_obj_set_style_border_width(ui_TouchCalTargetBox, 2, 0U);
    lv_obj_set_style_border_color(ui_TouchCalTargetBox, lv_color_hex(0x666666), 0U);
    lv_obj_set_style_radius(ui_TouchCalTargetBox, 8, 0U);

    ui_TouchCalRedDot = lv_obj_create(ui_TouchCal);
    lv_obj_set_size(ui_TouchCalRedDot, 18, 18);
    lv_obj_align(ui_TouchCalRedDot, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(ui_TouchCalRedDot, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE); /// Flags
    lv_obj_set_style_border_width(ui_TouchCalRedDot, 0, 0U);
    lv_obj_set_style_radius(ui_TouchCalRedDot, LV_RADIUS_CIRCLE, 0U);
    lv_obj_set_style_bg_opa(ui_TouchCalRedDot, LV_OPA_COVER, 0U);
    lv_obj_set_style_bg_color(ui_TouchCalRedDot, lv_color_hex(0xFF0000), 0U);

    ui_TouchCalProgressLabel = lv_label_create(ui_TouchCal);
    lv_obj_align(ui_TouchCalProgressLabel, LV_ALIGN_TOP_MID, 0, 220);
    lv_obj_set_style_text_color(ui_TouchCalProgressLabel, lv_color_hex(0xFFFFFF), 0U);
    lv_obj_set_style_text_font(ui_TouchCalProgressLabel, &ui_font_Cn32, 0U);
    lv_obj_clear_flag(ui_TouchCalProgressLabel, LV_OBJ_FLAG_CLICKABLE); /// Flags

    lv_obj_add_event_cb(ui_TouchCal, ui_event_TouchCalClicked, LV_EVENT_CLICKED, NULL);

    /* 进度刷新与返回动作由本文件负责，业务层只记录坐标与判定完成 */
    UiTouchCalView_SetProgressHandler(UiTouchCal_ProgressHandler);
    UiTouchCalView_SetCompleteHandler(UiTouchCal_ReturnHandler);
    UiTouchCalView_ResetPage();
}

void ui_TouchCal_screen_destroy(void)
{
    if (s_return_timer != NULL)
    {
        lv_timer_del(s_return_timer);
        s_return_timer = NULL;
    }

    UiTouchCalView_Deinit();

    if (ui_TouchCal != NULL)
    {
        lv_obj_del(ui_TouchCal);
    }

    ui_TouchCal = NULL;
    ui_TouchCalInstructionLabel = NULL;
    ui_TouchCalTargetBox = NULL;
    ui_TouchCalRedDot = NULL;
    ui_TouchCalProgressLabel = NULL;
}
