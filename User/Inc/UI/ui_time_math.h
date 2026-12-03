#ifndef __UI_TIME_MATH_H__
#define __UI_TIME_MATH_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

/** @brief 校验 24 小时制时、分、秒是否在合法范围内。 */
static inline bool UiTime_IsValid24(uint8_t hours, uint8_t minutes, uint8_t seconds)
{
    return (hours < 24U) && (minutes < 60U) && (seconds < 60U);
}

/** @brief 把 0..23 小时转换为 1..12 小时。 */
static inline uint8_t UiTime_To12Hour(uint8_t hours_24)
{
    uint8_t hours_12 = (uint8_t)(hours_24 % 12U);
    return (hours_12 == 0U) ? 12U : hours_12;
}

/** @brief 计算 12 小时滚筒索引：0 表示 12 点，1..11 表示 1..11 点。 */
static inline uint8_t UiTime_Hour24ToRollerIndex(uint8_t hours_24)
{
    return (uint8_t)(UiTime_To12Hour(hours_24) % 12U);
}

/** @brief 把 12 小时滚筒索引转换为 1..12 点。 */
static inline uint8_t UiTime_RollerIndexToHour12(uint16_t roller_index)
{
    return (roller_index == 0U) ? 12U : (uint8_t)roller_index;
}

/** @brief 把 1..12 点和 AM/PM 转换为 0..23 小时。 */
static inline uint8_t UiTime_To24Hour(uint8_t hours_12, bool is_pm)
{
    uint8_t hours_24 = (uint8_t)(hours_12 % 12U);
    return is_pm ? (uint8_t)(hours_24 + 12U) : hours_24;
}

#ifdef __cplusplus
}
#endif

#endif /* __UI_TIME_MATH_H__ */
