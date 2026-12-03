#ifndef __UI_TIME_MATH_H__
#define __UI_TIME_MATH_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

    static inline bool UiTime_IsValid24(uint8_t hours, uint8_t minutes, uint8_t seconds)
    {
        return (hours < 24U) && (minutes < 60U) && (seconds < 60U);
    }

#ifdef __cplusplus
}
#endif

#endif /* __UI_TIME_MATH_H__ */
