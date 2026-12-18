#include "ui_clock_view.h"

#include "app_clock.h"

#include "lvgl/lvgl.h"
#include "screens/ui_ClockDate.h"

#include <stdbool.h>
#include <stdint.h>

/* ================ 时钟页日期设置 ================ */

#define UI_CLOCKDATE_YEAR_BASE 2026U // 年滚轮起始年份
#define UI_CLOCKDATE_YEAR_COUNT 5U   // 年滚轮覆盖年份数（2026-2030）

/** @brief 设置确认按钮的结果反馈（true=成功绿色，false=失败红色） */
static void UiClockDateConfirm_SetResult(bool success)
{
    lv_obj_set_style_bg_color(ui_ConfirmButton,
                              lv_color_hex(success ? 0x2E7D32U : 0xC62828U),
                              (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}

/** @brief 加载当前 RTC 时间与日期到编辑器 */
void UiClockDateView_LoadClockDateEditor(void)
{
    AppClockDate_t clockdate;
    uint16_t full_year;

    if (AppClockDate_Get(&clockdate) == false)
    {
        return;
    }

    lv_roller_set_selected(ui_Hour24Roller, clockdate.hours, LV_ANIM_OFF);
    lv_roller_set_selected(ui_MinRoller, clockdate.minutes, LV_ANIM_OFF);
    lv_roller_set_selected(ui_SecRoller, clockdate.seconds, LV_ANIM_OFF);

    full_year = clockdate.year;

    /* 年滚轮只覆盖 UI_CLOCKDATE_YEAR_BASE..+COUNT-1，越界时钳位避免减法下溢 */
    if (full_year < UI_CLOCKDATE_YEAR_BASE)
    {
        full_year = UI_CLOCKDATE_YEAR_BASE;
    }
    else if (full_year >= (UI_CLOCKDATE_YEAR_BASE + UI_CLOCKDATE_YEAR_COUNT))
    {
        full_year = UI_CLOCKDATE_YEAR_BASE + UI_CLOCKDATE_YEAR_COUNT - 1U;
    }

    lv_roller_set_selected(ui_YearRoller, (uint16_t)(full_year - UI_CLOCKDATE_YEAR_BASE), LV_ANIM_OFF);
    lv_roller_set_selected(ui_MonthRoller, (uint16_t)(clockdate.month - 1U), LV_ANIM_OFF);
    lv_roller_set_selected(ui_DayRoller, (uint16_t)(clockdate.day - 1U), LV_ANIM_OFF);
}

/** @brief 从日期滚轮读值并写入 RTC
 *  @note 供生成文件的事件回调单独转发，业务逻辑不在 SquareLine 生成文件里
 */
void UiClockDateView_ConfirmFromRollers(void)
{
    AppClockDate_t clockdate = {0};
    uint16_t hours;
    uint16_t minutes;
    uint16_t seconds;
    uint16_t year;
    uint8_t month;
    uint8_t day;

    hours = lv_roller_get_selected(ui_Hour24Roller);
    minutes = lv_roller_get_selected(ui_MinRoller);
    seconds = lv_roller_get_selected(ui_SecRoller);
    month = (uint8_t)(lv_roller_get_selected(ui_MonthRoller) + 1U);
    day = (uint8_t)(lv_roller_get_selected(ui_DayRoller) + 1U);
    year = (uint16_t)(UI_CLOCKDATE_YEAR_BASE + lv_roller_get_selected(ui_YearRoller));

    clockdate.year = year;
    clockdate.month = month;
    clockdate.day = day;
    clockdate.hours = (uint8_t)hours;
    clockdate.minutes = (uint8_t)minutes;
    clockdate.seconds = (uint8_t)seconds;

    UiClockDateConfirm_SetResult(AppClockDate_Set(&clockdate));
}
