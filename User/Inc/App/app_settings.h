#ifndef __APP_SETTINGS_H__
#define __APP_SETTINGS_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#include "eeprom_map.h"

#define APP_SETTINGS_BRIGHTNESS_MIN 10U  // 亮度下限：0% 会与熄屏混淆
#define APP_SETTINGS_BRIGHTNESS_MAX 100U // 亮度上限
#define APP_SETTINGS_TIMEOUT_COUNT 5U    // 亮屏时间档位数量

#define APP_SETTINGS_DEFAULT_BRIGHTNESS 100U  // 默认亮度百分比
#define APP_SETTINGS_DEFAULT_TIMEOUT_INDEX 2U // 默认亮屏时间档位（15 秒）

    /* ================ 运行期配置 ================ */
    typedef struct
    {
        uint8_t brightness;    // 屏幕亮度百分比，10-100
        uint8_t timeout_index; // 亮屏时间档位索引，0-4 对应 5/10/15/30/60 秒
        bool wrist_wake;       // 抬腕亮屏开关（运动判定接入后消费）
        bool always_on;        // 屏幕常亮
    } AppSettings_t;

    bool AppSettings_Load(void);
    void AppSettings_Get(AppSettings_t *out);
    void AppSettings_SetBrightness(uint8_t percent);
    void AppSettings_SetTimeoutIndex(uint8_t index);
    void AppSettings_SetWristWake(bool enabled);
    void AppSettings_SetAlwaysOn(bool enabled);
    bool AppSettings_IsDirty(void);
    bool AppSettings_Flush(void);
    uint32_t AppSettings_GetTimeoutMs(uint8_t timeout_index);

#ifdef __cplusplus
}
#endif

#endif /* __APP_SETTINGS_H__ */
