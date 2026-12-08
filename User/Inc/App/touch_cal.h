#ifndef __TOUCH_CAL_H__
#define __TOUCH_CAL_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#define TOUCH_CAL_MAX_OFFSET              60    // 允许的最大偏移绝对值，单位像素
#define TOUCH_CAL_TAP_COUNT               5U    // 需要收集的点击次数
#define TOUCH_CAL_TARGET_HALF_SIZE        48U   // 目标框半边长，单位像素
#define TOUCH_CAL_RECORD_ADDR             0x00U // 记录在 EEPROM 中的起始地址
#define TOUCH_CAL_RECORD_SIZE             16U   // 记录长度
#define TOUCH_CAL_VERSION                 1U    // 记录版本

    bool TouchCal_Load(void);
    void TouchCal_Begin(void);
    void TouchCal_End(void);
    uint8_t TouchCal_AddPoint(uint16_t raw_x, uint16_t raw_y);
    bool TouchCal_IsActive(void);
    void TouchCal_GetOffset(int16_t *offset_x, int16_t *offset_y);

#ifdef __cplusplus
}
#endif

#endif /* __TOUCH_CAL_H__ */
