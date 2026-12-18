#include "ui_config_view.h"

#include "app_display.h"
#include "app_config.h"

#include "lvgl/lvgl.h"
#include "screens/ui_Config.h"

#include <stdbool.h>
#include <stdint.h>

/* ================ 设置页回显 ================ */

static bool s_config_save_requested = false; // 离开设置页后待通知后台落盘

/** @brief 把内存中的设置值回显到设置页控件 */
void UiConfigView_Load(void)
{
    AppConfig_t settings;

    if (ui_Config == NULL)
    {
        return;
    }

    s_config_save_requested = false;
    AppConfig_Get(&settings);

    if (settings.wrist_wake == true)
    {
        lv_obj_add_state(ui_WristWakeSwitch, LV_STATE_CHECKED);
    }
    else
    {
        lv_obj_clear_state(ui_WristWakeSwitch, LV_STATE_CHECKED);
    }

    if (settings.always_on == true)
    {
        lv_obj_add_state(ui_AlwaysOnSwitch, LV_STATE_CHECKED);
    }
    else
    {
        lv_obj_clear_state(ui_AlwaysOnSwitch, LV_STATE_CHECKED);
    }

    lv_dropdown_set_selected(ui_AutolockDropdown, settings.timeout_index);
    lv_slider_set_range(ui_BrightnessSlider, APP_CONFIG_BRIGHTNESS_MIN, APP_CONFIG_BRIGHTNESS_MAX);
    lv_slider_set_value(ui_BrightnessSlider, settings.brightness, LV_ANIM_OFF);
    lv_label_set_text_fmt(ui_BrightnessLabel, "屏幕亮度:%d%%", (int)settings.brightness);
}

/* ================ 保存请求 ================ */

/** @brief 离开设置页时登记一次保存请求，由显示任务消费后通知后台任务 */
void UiConfigView_OnExit(void)
{
    s_config_save_requested = true;
}

/** @brief 取走保存请求；没有请求时返回 false */
bool UiConfigView_TakeSaveRequest(void)
{
    bool requested = s_config_save_requested;
    s_config_save_requested = false;
    return requested;
}

/* ================ 设置项写入 ================ */

/** @brief 设置抬腕亮屏开关；本轮只保存值，运动判定接入后再消费 */
void UiConfigView_SetWristWake(bool enabled)
{
    AppConfig_SetWristWake(enabled);
}

/** @brief 设置亮度：屏幕点亮时立即应用到背光，并同步百分比标签 */
void UiConfigView_SetBrightness(uint8_t percent)
{
    AppConfig_t settings;

    AppDisplay_SetBrightness(percent);
    AppConfig_Get(&settings);

    lv_label_set_text_fmt(ui_BrightnessLabel, "屏幕亮度:%d%%", (int)settings.brightness);
}

/** @brief 设置亮屏时间档位，索引越界时忽略本次修改 */
void UiConfigView_SetTimeoutIndex(uint8_t index)
{
    AppConfig_SetTimeoutIndex(index);
}

/** @brief 设置屏幕常亮
 *  @note 从熄屏状态打开时立即点亮；关闭时由 AppDisplay 在超时后自然熄屏
 */
void UiConfigView_SetAlwaysOn(bool enabled)
{
    AppConfig_SetAlwaysOn(enabled);

    if ((enabled == true) && (AppDisplay_IsScreenOn() == false))
    {
        AppDisplay_Wake();
    }
}
