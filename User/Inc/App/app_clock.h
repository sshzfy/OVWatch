#ifndef __APP_CLOCK_H__
#define __APP_CLOCK_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

    /* ================ 时钟日期快照 ================ */
    typedef struct
    {
        uint16_t year;    // 完整年份，例如 2026
        uint8_t month;    // 1-12
        uint8_t day;      // 1-31
        uint8_t week_day; // 1=Monday … 7=Sunday（由日期推算，保证自洽）
        uint8_t hours;    // 0-23
        uint8_t minutes;  // 0-59
        uint8_t seconds;  // 0-59
    } AppClockDate_t;

    bool AppClockDate_Get(AppClockDate_t *out);
    bool AppClockDate_Set(const AppClockDate_t *in);

#ifdef __cplusplus
}
#endif

#endif /* __APP_CLOCK_H__ */
