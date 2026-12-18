#ifndef __APP_TOUCHCAL_H__
#define __APP_TOUCHCAL_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#define TOUCH_CAL_MAX_OFFSET 60        // 允许的最大偏移绝对值，单位像素
#define TOUCH_CAL_TAP_COUNT 5U         // 需要收集的点击次数
#define TOUCH_CAL_TARGET_HALF_SIZE 48U // 目标框半边长，单位像素
#define TOUCH_CAL_VERSION 1U           // 记录版本

    bool TouchCal_Load(void);
    void TouchCal_Begin(void);
    void TouchCal_End(void);
    uint8_t TouchCal_AddPoint(int32_t screen_x, int32_t screen_y);
    bool TouchCal_IsActive(void);
    bool TouchCal_Flush(void);
    bool TouchCal_IsSavePending(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_TOUCHCAL_H__ */
