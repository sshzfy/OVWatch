#include "app_clock.h"

#include "rtc.h"

#include <stdbool.h>

/* RTC 年份寄存器为 0-99，以 2000 年为基准 */
#define APP_CLOCK_YEAR_BASE 2000U

/* 平年各月天数，month 为 1-12 */
static const uint8_t s_days_in_month[12] = {
    31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U};

/** @brief 判断公历年份是否为闰年 */
static bool AppClock_IsLeapYear(uint16_t year)
{
    if ((year % 400U) == 0U)
    {
        return true;
    }
    if ((year % 100U) == 0U)
    {
        return false;
    }

    return (year % 4U) == 0U;
}

/** @brief 读取一次 RTC 时间与日期 */
bool AppClock_Get(AppClock_t *out)
{
    RTC_TimeTypeDef rtc_time = {0};
    RTC_DateTypeDef rtc_date = {0};

    if (out == NULL)
    {
        return false;
    }

    if (HAL_RTC_GetTime(&hrtc, &rtc_time, RTC_FORMAT_BIN) != HAL_OK)
    {
        return false;
    }
    if (HAL_RTC_GetDate(&hrtc, &rtc_date, RTC_FORMAT_BIN) != HAL_OK)
    {
        return false;
    }

    out->year = (uint16_t)(APP_CLOCK_YEAR_BASE + rtc_date.Year);
    out->month = rtc_date.Month;
    out->day = rtc_date.Date;
    out->week_day = rtc_date.WeekDay;
    out->hours = rtc_time.Hours;
    out->minutes = rtc_time.Minutes;
    out->seconds = rtc_time.Seconds;

    return true;
}

/** @brief 写入 RTC 时间与日期 */
bool AppClock_Set(const AppClock_t *in)
{
    RTC_TimeTypeDef set_time = {0};
    RTC_DateTypeDef set_date = {0};

    if (in == NULL)
    {
        return false;
    }

    set_time.Hours = in->hours;
    set_time.Minutes = in->minutes;
    set_time.Seconds = in->seconds;
    set_time.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
    set_time.StoreOperation = RTC_STOREOPERATION_RESET;

    if (HAL_RTC_SetTime(&hrtc, &set_time, RTC_FORMAT_BIN) != HAL_OK)
    {
        return false;
    }

    set_date.Year = (uint8_t)(in->year - APP_CLOCK_YEAR_BASE);
    set_date.Month = in->month;
    set_date.Date = in->day;
    /* WeekDay 是 RTC 必填字段，由日期推算保证与年月日一致；
     * 页面不向用户暴露星期选择，也不依赖调用方传入的值 */
    set_date.WeekDay = AppClock_WeekDay(in->year, in->month, in->day);

    if (HAL_RTC_SetDate(&hrtc, &set_date, RTC_FORMAT_BIN) != HAL_OK)
    {
        return false;
    }

    return true;
}

/** @brief 判断 24 小时制时间是否合法 */
bool AppClock_TimeIsValid(uint8_t hours, uint8_t minutes, uint8_t seconds)
{
    return (hours < 24U) && (minutes < 60U) && (seconds < 60U);
}

/** @brief 取公历某月天数，month 为 1-12；非法月份返回 0 */
uint8_t AppClock_DaysInMonth(uint16_t year, uint8_t month)
{
    if ((month < 1U) || (month > 12U))
    {
        return 0U;
    }
    if ((month == 2U) && (AppClock_IsLeapYear(year) == true))
    {
        return 29U;
    }

    return s_days_in_month[month - 1U];
}

/** @brief 判断公历日期是否合法（含闰年与月份天数校验） */
bool AppClock_DateIsValid(uint16_t year, uint8_t month, uint8_t day)
{
    uint8_t days_in_month;

    if ((year < 2000U) || (year > 2099U))
    {
        return false;
    }
    if (day == 0U)
    {
        return false;
    }

    days_in_month = AppClock_DaysInMonth(year, month);

    return (days_in_month != 0U) && (day <= days_in_month);
}

/** @brief 由公历日期推算 RTC 星期字段（1=Monday … 7=Sunday）
 *         用 Sakamoto 算法，保证星期与年月日自洽
 */
uint8_t AppClock_WeekDay(uint16_t year, uint8_t month, uint8_t day)
{
    static const uint8_t s_offset[12] = {0U, 3U, 2U, 5U, 0U, 3U, 5U, 1U, 4U, 6U, 2U, 4U};
    uint32_t y = (uint32_t)year;
    uint32_t weekday;

    if ((month < 1U) || (month > 12U) || (day == 0U))
    {
        return (uint8_t)RTC_WEEKDAY_MONDAY;
    }

    if (month < 3U)
    {
        y--;
    }

    weekday = (y + (y / 4U) - (y / 100U) + (y / 400U) +
               (uint32_t)s_offset[month - 1U] + (uint32_t)day) %
              7U;

    return (weekday == 0U) ? (uint8_t)RTC_WEEKDAY_SUNDAY : (uint8_t)weekday;
}
