#include "ui_view.h"

#include "app_display.h"
#include "app_settings.h"

#include "lvgl/lvgl.h"
#include "screens/ui_Config.h"

#include <stdbool.h>
#include <stdint.h>

/* ================ 设置页回显 ================ */

/** @brief 把内存中的设置值回显到设置页控件 */
void UiConfigView_Load(void)
{
    AppSettings_t settings;

    if (ui_Config == NULL)
    {
        return;
    }

    AppSettings_Get(&settings);

    if (ui_Slider1 != NULL)
    {
        lv_slider_set_range(ui_Slider1, APP_SETTINGS_BRIGHTNESS_MIN, APP_SETTINGS_BRIGHTNESS_MAX);
        lv_slider_set_value(ui_Slider1, settings.brightness, LV_ANIM_OFF);
    }
    if (ui_ConfigLabel4 != NULL)
    {
        lv_label_set_text_fmt(ui_ConfigLabel4, "%d%%", (int)settings.brightness);
    }
    if (ui_ConfigDropdown0 != NULL)
    {
        lv_dropdown_set_selected(ui_ConfigDropdown0, settings.timeout_index);
    }
    if (ui_ConfigSwitch0 != NULL)
    {
        if (settings.wrist_wake == true)
        {
            lv_obj_add_state(ui_ConfigSwitch0, LV_STATE_CHECKED);
        }
        else
        {
            lv_obj_clear_state(ui_ConfigSwitch0, LV_STATE_CHECKED);
        }
    }
    if (ui_ConfigSwitch1 != NULL)
    {
        if (settings.always_on == true)
        {
            lv_obj_add_state(ui_ConfigSwitch1, LV_STATE_CHECKED);
        }
        else
        {
            lv_obj_clear_state(ui_ConfigSwitch1, LV_STATE_CHECKED);
        }
    }
}

/* ================ 设置项写入 ================ */

/** @brief 设置抬腕亮屏开关；本轮只保存值，运动判定接入后再消费 */
void UiConfigView_SetWristWake(bool enabled)
{
    AppSettings_SetWristWake(enabled);
}

/** @brief 设置亮度：屏幕点亮时立即应用到背光，并同步百分比标签 */
void UiConfigView_SetBrightness(uint8_t percent)
{
    AppSettings_t settings;

    AppDisplay_SetBrightness(percent);
    AppSettings_Get(&settings);

    if (ui_ConfigLabel4 != NULL)
    {
        lv_label_set_text_fmt(ui_ConfigLabel4, "%d%%", (int)settings.brightness);
    }
}

/** @brief 设置亮屏时间档位，索引越界时忽略本次修改 */
void UiConfigView_SetTimeoutIndex(uint8_t index)
{
    AppSettings_SetTimeoutIndex(index);
}

/** @brief 设置屏幕常亮
 *  @note 从熄屏状态打开时立即点亮；关闭时由 AppDisplay 在超时后自然熄屏
 */
void UiConfigView_SetAlwaysOn(bool enabled)
{
    AppSettings_SetAlwaysOn(enabled);

    if ((enabled == true) && (AppDisplay_IsScreenOn() == false))
    {
        AppDisplay_Wake();
    }
}
