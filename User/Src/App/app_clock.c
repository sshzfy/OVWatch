#include "app_clock.h"

#include "rtc.h"

#include <stdbool.h>

/* RTC 年份寄存器为 0-99，以 2000 年为基准 */
#define APP_CLOCK_YEAR_BASE 2000U

/* 平年各月天数，month 为 1-12 */
static const uint8_t s_days_in_month[12] = {
    31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U};

/* ================ 日期时间校验与星期推算 ================ */

/** @brief 判断公历年份是否为闰年 */
static bool AppClockDate_IsLeapYear(uint16_t year)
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

/** @brief 判断 24 小时制时间是否合法 */
static bool AppClockDate_TimeIsValid(uint8_t hours, uint8_t minutes, uint8_t seconds)
{
    return (hours < 24U) && (minutes < 60U) && (seconds < 60U);
}

/** @brief 取公历某月天数，month 为 1-12 */
static uint8_t AppClockDate_DaysInMonth(uint16_t year, uint8_t month)
{
    if ((month == 2U) && (AppClockDate_IsLeapYear(year) == true))
    {
        return 29U;
    }

    return s_days_in_month[month - 1U];
}

/** @brief 判断公历日期是否合法（含闰年与月份天数校验） */
static bool AppClockDate_DateIsValid(uint16_t year, uint8_t month, uint8_t day)
{
    if ((year < 2000U) || (year > 2099U) || (month < 1U) || (month > 12U) || (day == 0U))
    {
        return false;
    }

    return day <= AppClockDate_DaysInMonth(year, month);
}

/** @brief 由公历日期推算 RTC 星期字段（1=Monday … 7=Sunday）
 *         用 Sakamoto 算法，保证星期与年月日自洽；调用前日期必须已通过校验
 */
static uint8_t AppClockDate_WeekDay(uint16_t year, uint8_t month, uint8_t day)
{
    static const uint8_t s_offset[12] = {0U, 3U, 2U, 5U, 0U, 3U, 5U, 1U, 4U, 6U, 2U, 4U};
    uint32_t y = (uint32_t)year;
    uint32_t weekday;

    if (month < 3U)
    {
        y--;
    }

    weekday = (y + (y / 4U) - (y / 100U) + (y / 400U) +
               (uint32_t)s_offset[month - 1U] + (uint32_t)day) %
              7U;

    return (weekday == 0U) ? (uint8_t)RTC_WEEKDAY_SUNDAY : (uint8_t)weekday;
}

/* ================ RTC 读写 ================ */

/** @brief 读取一次 RTC 时间与日期；日期或时间非法时返回 false
 *  @param out 输出快照
 *  @return true 表示读取成功且字段合法
 *  @note 星期字段由年月日推算，不直接使用 RTC 寄存器中的星期值
 */
bool AppClockDate_Get(AppClockDate_t *out)
{
    RTC_TimeTypeDef rtc_time = {0};
    RTC_DateTypeDef rtc_date = {0};
    uint16_t year;
    uint8_t month;
    uint8_t day;

    if (HAL_RTC_GetTime(&hrtc, &rtc_time, RTC_FORMAT_BIN) != HAL_OK)
    {
        return false;
    }
    if (HAL_RTC_GetDate(&hrtc, &rtc_date, RTC_FORMAT_BIN) != HAL_OK)
    {
        return false;
    }

    year = (uint16_t)(APP_CLOCK_YEAR_BASE + rtc_date.Year);
    month = rtc_date.Month;
    day = rtc_date.Date;

    if ((AppClockDate_TimeIsValid(rtc_time.Hours, rtc_time.Minutes, rtc_time.Seconds) == false) ||
        (AppClockDate_DateIsValid(year, month, day) == false))
    {
        return false;
    }

    out->year = year;
    out->month = month;
    out->day = day;
    out->week_day = AppClockDate_WeekDay(year, month, day);
    out->hours = rtc_time.Hours;
    out->minutes = rtc_time.Minutes;
    out->seconds = rtc_time.Seconds;

    return true;
}

/** @brief 写入 RTC 时间与日期；输入非法时不写入
 *  @param in 待写入的快照
 *  @return true 表示时间与日期都写入成功
 *  @note 星期字段由年月日推算，忽略调用方传入的值。
 *        时间写成功但日期写失败时返回 false，此时 RTC 处于部分更新状态。
 */
bool AppClockDate_Set(const AppClockDate_t *in)
{
    RTC_TimeTypeDef set_time = {0};
    RTC_DateTypeDef set_date = {0};

    if ((AppClockDate_TimeIsValid(in->hours, in->minutes, in->seconds) == false) ||
        (AppClockDate_DateIsValid(in->year, in->month, in->day) == false))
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
    set_date.WeekDay = AppClockDate_WeekDay(in->year, in->month, in->day);

    if (HAL_RTC_SetDate(&hrtc, &set_date, RTC_FORMAT_BIN) != HAL_OK)
    {
        return false;
    }

    return true;
}
