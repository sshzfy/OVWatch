#ifndef __APP_CLOCK_H__
#define __APP_CLOCK_H__

/* 时钟业务：RTC 的读写与公历校验。
 * 这里是工程中唯一直接调用 HAL_RTC_* 的模块，
 * UI 层只通过 AppClock_* 访问时间，不再包含 rtc.h 或 hrtc。
 */

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

    /* ================ 时钟快照 ================ */
    typedef struct
    {
        uint16_t year;    // 完整年份，例如 2026
        uint8_t month;    // 1-12
        uint8_t day;      // 1-31
        uint8_t week_day; // 1=Monday … 7=Sunday（由日期推算，保证自洽）
        uint8_t hours;    // 0-23
        uint8_t minutes;  // 0-59
        uint8_t seconds;  // 0-59
    } AppClock_t;

    /** @brief 读取一次 RTC 时间与日期
     *  @param out 输出快照，不得为 NULL
     *  @return true 表示读取成功
     */
    bool AppClock_Get(AppClock_t *out);

    /** @brief 写入 RTC 时间与日期
     *  @param in 待写入的快照，不得为 NULL
     *  @return true 表示时间与日期都写入成功
     *  @note 星期字段由年月日推算，忽略调用方传入的值。
     *        时间写成功但日期写失败时返回 false，此时 RTC 处于部分更新状态。
     */
    bool AppClock_Set(const AppClock_t *in);

    /* ================ 公历校验 ================ */
    bool AppClock_TimeIsValid(uint8_t hours, uint8_t minutes, uint8_t seconds);
    bool AppClock_DateIsValid(uint16_t year, uint8_t month, uint8_t day);
    uint8_t AppClock_DaysInMonth(uint16_t year, uint8_t month);
    uint8_t AppClock_WeekDay(uint16_t year, uint8_t month, uint8_t day);

#ifdef __cplusplus
}
#endif

#endif /* __APP_CLOCK_H__ */
