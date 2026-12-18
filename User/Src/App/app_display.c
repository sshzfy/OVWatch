#include "app_display.h"

#include "app_config.h"
#include "lcd.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stdbool.h>
#include <stdint.h>

#define APP_DISPLAY_RELEASE_SAMPLES 2U // 连续两帧松手才解除手势拦截

static bool s_screen_on = true;          // 屏幕当前是否点亮
static bool s_stay_awake = false;        // 外部业务要求保持亮屏（例如触摸校准期间）
static bool s_wake_touch_active = false; // 唤醒后的接触是否仍在拦截手势
static uint8_t s_released_samples = 0U;  // 连续松手采样计数
static TickType_t s_last_activity = 0U;  // 最近一次触摸活动时间

/* ================ 背光与初始化 ================ */

/** @brief 点亮屏幕并应用当前亮度 */
static void AppDisplay_BacklightOn(void)
{
    AppConfig_t settings;

    AppConfig_Get(&settings);
    Lcd_SetBacklightPercent(settings.brightness);
}

/** @brief 初始化熄屏状态机并应用当前亮度 */
void AppDisplay_Init(void)
{
    s_screen_on = true;
    s_stay_awake = false;
    s_wake_touch_active = false;
    s_released_samples = 0U;
    s_last_activity = xTaskGetTickCount();

    AppDisplay_BacklightOn();
}

/** @brief 设置亮度（来自用户调整）
 *  @param percent 亮度百分比
 *  @note 熄屏状态下只记录数值，不点亮屏幕
 */
void AppDisplay_SetBrightness(uint8_t percent)
{
    AppConfig_t settings;

    AppConfig_SetBrightness(percent);
    AppConfig_Get(&settings);

    if (s_screen_on == true)
    {
        Lcd_SetBacklightPercent(settings.brightness);
    }
}

/* ================ 亮屏状态机 ================ */

/** @brief 设置是否由外部业务保持亮屏
 *  @param enabled true 表示业务进行中，不触发超时熄屏
 */
void AppDisplay_SetStayAwake(bool enabled)
{
    s_stay_awake = enabled;
}

/** @brief 每轮主循环调用：处理熄屏超时与触摸唤醒
 *  @param touched 本轮触摸是否处于按下状态
 *  @return true 表示本轮刚从熄屏状态被触摸唤醒
 */
bool AppDisplay_Tick(bool touched)
{
    bool wake = false;
    TickType_t now = xTaskGetTickCount();
    AppConfig_t settings;

    /* 业务要求保持亮屏期间（如触摸校准）不做超时熄屏，手势由调用方拦截 */
    if (s_stay_awake == true)
    {
        s_last_activity = now;
        s_wake_touch_active = false;
        s_released_samples = APP_DISPLAY_RELEASE_SAMPLES;
        return false;
    }

    if (touched == true)
    {
        s_last_activity = now;
        s_released_samples = 0U;

        if (s_screen_on == false)
        {
            s_screen_on = true;
            s_wake_touch_active = true;
            AppDisplay_BacklightOn();
            wake = true;
        }
    }
    else
    {
        if (s_released_samples < APP_DISPLAY_RELEASE_SAMPLES)
        {
            s_released_samples++;
        }
        else
        {
            s_wake_touch_active = false;
        }

        if (s_screen_on == true)
        {
            AppConfig_Get(&settings);
            if ((settings.always_on == false) &&
                ((uint32_t)(now - s_last_activity) >= pdMS_TO_TICKS(AppConfig_GetTimeoutMs(settings.timeout_index))))
            {
                s_screen_on = false;
                Lcd_SetBacklightPercent(0U);
            }
        }
    }

    return wake;
}

/* ================ 状态查询与唤醒 ================ */

/** @brief 唤醒接触尚未完全结束时返回 true，调用方应丢弃本轮手势 */
bool AppDisplay_ShouldIgnoreGesture(void)
{
    return s_wake_touch_active;
}

/** @brief 当前屏幕是否点亮 */
bool AppDisplay_IsScreenOn(void)
{
    return s_screen_on;
}

/** @brief 强制点亮屏幕并应用当前亮度，同时重置超时计时
 *  @note 用于"常亮"开关从熄屏状态打开时，以及任何需要立即亮屏的场景
 */
void AppDisplay_Wake(void)
{
    s_screen_on = true;
    s_last_activity = xTaskGetTickCount();

    AppDisplay_BacklightOn();
}
