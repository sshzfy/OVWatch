#include "ui_view.h"

#include "app_clock.h"

#include "lvgl/lvgl.h"
#include "screens/ui_Clock.h"
#include "screens/ui_Home.h"

#include <stdbool.h>
#include <stdint.h>

/* ================ 首页时间显示 ================ */

static const char *s_week_days[] = {"Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat.", "Sun."};

static uint8_t s_last_time_hour = 0xFFU;   // 上次刷新的小时
static uint8_t s_last_time_minute = 0xFFU; // 上次刷新的分钟
static uint8_t s_last_date_year = 0xFFU;   // 上次刷新的年份
static uint8_t s_last_date_month = 0xFFU;  // 上次刷新的月份
static uint8_t s_last_date_day = 0xFFU;    // 上次刷新的日期

/** @brief 更新首页时间显示控件 */
void UiHomeView_UpdateTime(void)
{
    AppClock_t clock;
    int32_t elapsed_time;

    if ((ui_Home == NULL) || (ui_TimeLabel == NULL) || (ui_DateLabel == NULL) || (ui_ElapsedtimeBar == NULL))
    {
        return;
    }

    if (AppClock_Get(&clock) == false)
    {
        return;
    }

    if ((clock.year != s_last_date_year) ||
        (clock.month != s_last_date_month) ||
        (clock.day != s_last_date_day))
    {
        if ((clock.week_day >= 1U) && (clock.week_day <= 7U))
        {
            lv_label_set_text_fmt(ui_DateLabel, "%02d-%02d-%02d %s",
                                  clock.year, clock.month, clock.day,
                                  s_week_days[clock.week_day - 1U]);
        }
        s_last_date_year = clock.year;
        s_last_date_month = clock.month;
        s_last_date_day = clock.day;
    }

    if ((clock.hours != s_last_time_hour) || (clock.minutes != s_last_time_minute))
    {
        lv_label_set_text_fmt(ui_TimeLabel, "%02d:%02d", clock.hours, clock.minutes);
        s_last_time_hour = clock.hours;
        s_last_time_minute = clock.minutes;

        elapsed_time = (int32_t)((clock.hours * 60U) + clock.minutes);
        lv_bar_set_value(ui_ElapsedtimeBar, elapsed_time, LV_ANIM_OFF);
    }
}

/** @brief 进入首页时重置时间/日期缓存并回填时间与传感器 Arc
 *  @note 页面被销毁重建后控件指针可能复用，必须清空“上次值”缓存强制重绘；
 *        传感器 Arc 在第一次上电数据到达后可被覆盖，因此重置时不要求缓存有效。
 */
void UiHomeView_Load(void)
{
    s_last_time_hour = 0xFFU;
    s_last_time_minute = 0xFFU;
    s_last_date_year = 0xFFU;
    s_last_date_month = 0xFFU;
    s_last_date_day = 0xFFU;

    UiHomeView_UpdateTime();
    UiSensorView_LoadHomePage();
}

/* ================ 时钟页日期设置 ================ */

/** @brief 判断 24 小时制时间是否合法 */
bool UiClockDateView_TimeIsValid(uint8_t hours, uint8_t minutes, uint8_t seconds)
{
    return AppClock_TimeIsValid(hours, minutes, seconds);
}

/** @brief 取公历某月天数，month 为 1-12 */
uint8_t UiClockDateView_DaysInMonth(uint16_t year, uint8_t month)
{
    return AppClock_DaysInMonth(year, month);
}

/** @brief 判断公历日期是否合法（含闰年与月份天数校验），年份为完整年份如 2026 */
bool UiClockDateView_DateIsValid(uint16_t year, uint8_t month, uint8_t day)
{
    return AppClock_DateIsValid(year, month, day);
}

/** @brief 由公历日期推算 RTC 星期字段（1=Monday … 7=Sunday） */
uint8_t UiClockDateView_WeekDay(uint16_t year, uint8_t month, uint8_t day)
{
    return AppClock_WeekDay(year, month, day);
}

/** @brief 加载当前 RTC 时间与日期到编辑器 */
void UiClockDateView_LoadClockDateEditor(void)
{
    AppClock_t clock;
    uint16_t full_year;
    uint8_t days_in_month; // 该月份的天数

    if ((ui_Hour24Roller == NULL) || (ui_MinRoller == NULL) || (ui_SecRoller == NULL))
    {
        return;
    }
    if ((ui_YearRoller == NULL) || (ui_MonthRoller == NULL) || (ui_DayRoller == NULL))
    {
        return;
    }
    if (AppClock_Get(&clock) == false)
    {
        return;
    }

    lv_roller_set_selected(ui_Hour24Roller, clock.hours, LV_ANIM_OFF);
    lv_roller_set_selected(ui_MinRoller, clock.minutes, LV_ANIM_OFF);
    lv_roller_set_selected(ui_SecRoller, clock.seconds, LV_ANIM_OFF);

    full_year = clock.year;

    /* 年滚轮只覆盖 UI_CLOCK_YEAR_BASE..+COUNT-1，越界时钳位避免减法下溢 */
    if (full_year < UI_CLOCK_YEAR_BASE)
    {
        full_year = UI_CLOCK_YEAR_BASE;
    }
    else if (full_year >= (UI_CLOCK_YEAR_BASE + UI_CLOCK_YEAR_COUNT))
    {
        full_year = UI_CLOCK_YEAR_BASE + UI_CLOCK_YEAR_COUNT - 1U;
    }

    lv_roller_set_selected(ui_YearRoller, (uint16_t)(full_year - UI_CLOCK_YEAR_BASE), LV_ANIM_OFF);
    lv_roller_set_selected(ui_MonthRoller, (uint16_t)(clock.month - 1U), LV_ANIM_OFF);

    days_in_month = AppClock_DaysInMonth(full_year, clock.month);
    if ((days_in_month != 0U) && (clock.day > days_in_month))
    {
        lv_roller_set_selected(ui_DayRoller, (uint16_t)(days_in_month - 1U), LV_ANIM_OFF);
    }
    else if (clock.day >= 1U)
    {
        lv_roller_set_selected(ui_DayRoller, (uint16_t)(clock.day - 1U), LV_ANIM_OFF);
    }
}

/** @brief 设置确认按钮的结果反馈（true=成功绿色，false=失败红色） */
void UiClockDateConfirm_SetResult(bool success)
{
    if (ui_ConfirmButton == NULL)
    {
        return;
    }

    lv_obj_set_style_bg_color(ui_ConfirmButton,
                              lv_color_hex(success ? 0x2E7D32U : 0xC62828U),
                              (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}

/** @brief 从日期滚轮读值并写入 RTC
 *  @note 供生成文件的事件回调单独转发，业务逻辑不在 SquareLine 生成文件里
 */
void UiClockView_ConfirmFromRollers(void)
{
    AppClock_t clock;
    uint16_t hours;
    uint16_t minutes;
    uint16_t seconds;
    uint16_t year;
    uint8_t month;
    uint8_t day;

    if ((ui_Hour24Roller == NULL) || (ui_MinRoller == NULL) || (ui_SecRoller == NULL) ||
        (ui_MonthRoller == NULL) || (ui_DayRoller == NULL) || (ui_YearRoller == NULL))
    {
        return;
    }

    hours = lv_roller_get_selected(ui_Hour24Roller);
    minutes = lv_roller_get_selected(ui_MinRoller);
    seconds = lv_roller_get_selected(ui_SecRoller);
    month = (uint8_t)(lv_roller_get_selected(ui_MonthRoller) + 1U);
    day = (uint8_t)(lv_roller_get_selected(ui_DayRoller) + 1U);
    year = (uint16_t)(UI_CLOCK_YEAR_BASE + lv_roller_get_selected(ui_YearRoller));

    if (!AppClock_TimeIsValid((uint8_t)hours, (uint8_t)minutes, (uint8_t)seconds))
    {
        UiClockDateConfirm_SetResult(false);
        return;
    }

    /* 闰年与月份天数校验：例如 2026-02-29 会被拒绝 */
    if (!AppClock_DateIsValid(year, month, day))
    {
        UiClockDateConfirm_SetResult(false);
        return;
    }

    clock.year = year;
    clock.month = month;
    clock.day = day;
    clock.week_day = AppClock_WeekDay(year, month, day);
    clock.hours = (uint8_t)hours;
    clock.minutes = (uint8_t)minutes;
    clock.seconds = (uint8_t)seconds;

    UiClockDateConfirm_SetResult(AppClock_Set(&clock));
}
