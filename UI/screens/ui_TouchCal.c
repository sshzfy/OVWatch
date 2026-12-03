#include "ui_TouchCal.h"

#include "lcd.h"
#include "touch.h"
#include "ui.h"
#include "ui_navigation.h"

#define UI_TOUCH_CAL_RETURN_DELAY_MS 300U

LV_FONT_DECLARE(ui_font_Cn16);
LV_FONT_DECLARE(ui_font_Cn32);

lv_obj_t *ui_TouchCal = NULL;

static lv_obj_t *s_progress_label = NULL; // 校准进度标签
static lv_timer_t *s_return_timer = NULL; // 返回定时器
static bool s_completed = false;          // 校准是否完成

/** @brief 刷新 x/5 进度。 */
static void UiTouchCal_UpdateProgress(uint8_t progress)
{
    if (s_progress_label != NULL)
    {
        lv_label_set_text_fmt(s_progress_label, "%u/%u", (unsigned)progress, (unsigned)TOUCH_CAL_TAP_COUNT);
    }
}

/** @brief 重置页面显示，不重复清除存储。 */
static void UiTouchCal_ResetPage(void)
{
    s_completed = false;
    UiTouchCal_UpdateProgress(0U);
}

/** @brief 校准结束后返回上一页面。 */
static void UiTouchCal_ReturnTimer(lv_timer_t *timer)
{
    s_return_timer = NULL;
    lv_timer_del(timer);

    Touch_CalEnd();
    s_completed = false;
    UiNavigation_Back();
}

/** @brief 屏幕点击回调。 */
static void UiTouchCal_Clicked(lv_event_t *event)
{
    lv_indev_t *indev;
    lv_point_t point;
    uint8_t progress;

    if ((Touch_CalIsActive() == false) || (s_completed == true))
    {
        return;
    }

    indev = lv_event_get_indev(event);
    if (indev == NULL)
    {
        return;
    }

    lv_indev_get_point(indev, &point);
    if ((point.x < 0) || (point.y < 0))
    {
        return;
    }

    progress = Touch_CalAddPoint((uint16_t)point.x, (uint16_t)point.y);
    UiTouchCal_UpdateProgress(progress);

    if (progress < TOUCH_CAL_TAP_COUNT)
    {
        return;
    }

    s_completed = true;
    s_return_timer = lv_timer_create(UiTouchCal_ReturnTimer, UI_TOUCH_CAL_RETURN_DELAY_MS, NULL);
    if (s_return_timer == NULL)
    {
        Touch_CalEnd();
        s_completed = false;
        UiNavigation_Back();
    }
}

/** @brief 创建极简校准页面。 */
void UiTouchCal_screen_init(void)
{
    lv_obj_t *instruction_label; // 指令标签
    lv_obj_t *target_box;        // 目标框
    lv_obj_t *red_dot;           // 红点

    if (ui_TouchCal != NULL)
    {
        return;
    }

    ui_TouchCal = lv_obj_create(NULL);
    lv_obj_clear_flag(ui_TouchCal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui_TouchCal, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(ui_TouchCal, lv_color_hex(0x000000), 0U);
    lv_obj_set_style_bg_opa(ui_TouchCal, LV_OPA_COVER, 0U);
    lv_obj_set_style_border_width(ui_TouchCal, 0, 0U);
    lv_obj_add_event_cb(ui_TouchCal, UiTouchCal_Clicked, LV_EVENT_CLICKED, NULL);

    instruction_label = lv_label_create(ui_TouchCal);
    lv_obj_set_width(instruction_label, 220);
    lv_label_set_text(instruction_label, "点击红点区域5次");
    lv_obj_set_style_text_align(instruction_label, LV_TEXT_ALIGN_CENTER, 0U);
    lv_obj_align(instruction_label, LV_ALIGN_TOP_MID, 0, 38);
    lv_obj_set_style_text_color(instruction_label, lv_color_hex(0xFFFFFF), 0U);
    lv_obj_set_style_text_font(instruction_label, &ui_font_Cn16, 0U);
    lv_obj_clear_flag(instruction_label, LV_OBJ_FLAG_CLICKABLE);

    target_box = lv_obj_create(ui_TouchCal);
    lv_obj_set_size(target_box, TOUCH_CAL_TARGET_HALF_SIZE * 2U, TOUCH_CAL_TARGET_HALF_SIZE * 2U);
    lv_obj_align(target_box, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(target_box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(target_box, LV_OPA_TRANSP, 0U);
    lv_obj_set_style_border_width(target_box, 2, 0U);
    lv_obj_set_style_border_color(target_box, lv_color_hex(0x666666), 0U);
    lv_obj_set_style_radius(target_box, 8, 0U);

    red_dot = lv_obj_create(ui_TouchCal);
    lv_obj_set_size(red_dot, 18, 18);
    lv_obj_align(red_dot, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(red_dot, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(red_dot, 0, 0U);
    lv_obj_set_style_radius(red_dot, LV_RADIUS_CIRCLE, 0U);
    lv_obj_set_style_bg_opa(red_dot, LV_OPA_COVER, 0U);
    lv_obj_set_style_bg_color(red_dot, lv_color_hex(0xFF0000), 0U);

    s_progress_label = lv_label_create(ui_TouchCal);
    lv_obj_align(s_progress_label, LV_ALIGN_TOP_MID, 0, 220);
    lv_obj_set_style_text_color(s_progress_label, lv_color_hex(0xFFFFFF), 0U);
    lv_obj_set_style_text_font(s_progress_label, &ui_font_Cn32, 0U);
    lv_obj_clear_flag(s_progress_label, LV_OBJ_FLAG_CLICKABLE);

    UiTouchCal_ResetPage();
}

/** @brief 销毁校准页面。 */
void UiTouchCal_screen_destroy(void)
{
    if (s_return_timer != NULL)
    {
        lv_timer_del(s_return_timer);
        s_return_timer = NULL;
    }

    Touch_CalEnd();

    if (ui_TouchCal != NULL)
    {
        lv_obj_del(ui_TouchCal);
    }

    ui_TouchCal = NULL;
    s_progress_label = NULL;
    s_completed = false;
}

/** @brief 开始一次新校准；Begin 内部会清除旧 EEPROM 参数。 */
bool UiTouchCal_Start(void)
{
    if (Touch_CalIsActive() == true)
    {
        return false;
    }

    Touch_CalBegin();
    UiTouchCal_ResetPage();
    UiNavigation_GoTo(UI_PAGE_TOUCH_CALIBRATION);

    if (ui_TouchCal == NULL)
    {
        Touch_CalEnd();
        return false;
    }

    return true;
}
