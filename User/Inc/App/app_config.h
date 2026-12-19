#ifndef __APP_CONFIG_H__
#define __APP_CONFIG_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#define APP_CONFIG_BRIGHTNESS_MIN 10U  // 亮度下限：0% 会与熄屏混淆
#define APP_CONFIG_BRIGHTNESS_MAX 100U // 亮度上限
#define APP_CONFIG_TIMEOUT_COUNT 5U    // 亮屏时间档位数量

#define APP_CONFIG_DEFAULT_BRIGHTNESS 100U  // 默认亮度百分比
#define APP_CONFIG_DEFAULT_TIMEOUT_INDEX 2U // 默认亮屏时间档位（15 秒）

    /* ================ 运行期配置 ================ */
    typedef struct
    {
        uint8_t brightness;    // 屏幕亮度百分比，10-100
        uint8_t timeout_index; // 亮屏时间档位索引，0-4 对应 5/10/15/30/60 秒
        bool wrist_wake;       // 抬腕亮屏开关（运动判定接入后消费）
        bool always_on;        // 屏幕常亮
    } AppConfig_t;

    bool AppConfig_Load(void);
    void AppConfig_Get(AppConfig_t *out);
    void AppConfig_SetBrightness(uint8_t percent);
    void AppConfig_SetTimeoutIndex(uint8_t index);
    void AppConfig_SetWristWake(bool enabled);
    void AppConfig_SetAlwaysOn(bool enabled);
    bool AppConfig_IsDirty(void);
    bool AppConfig_Flush(void);
    void AppConfig_RequestSave(void);
    bool AppConfig_TakeSaveRequest(void);
    uint32_t AppConfig_GetTimeoutMs(uint8_t timeout_index);

#ifdef __cplusplus
}
#endif

#endif /* __APP_CONFIG_H__ */
