#include "ui_sensor_view.h"

#include "lvgl/lvgl.h"
#include "screens/ui_Environment.h"
#include "screens/ui_Home.h"

#include <stdbool.h>
#include <stdint.h>

#define UI_SENSOR_TEMP_MIN_C (-20.0)   // 温度范围：-20℃
#define UI_SENSOR_TEMP_MAX_C 60.0      // 温度范围：60℃
#define UI_SENSOR_HUMIDITY_MIN_PCT 0   // 湿度范围：0-100%
#define UI_SENSOR_HUMIDITY_MAX_PCT 100 // 湿度范围：0-100%

static bool s_values_valid = false;
static bool s_home_ranges_configured = false;
static int32_t s_last_temperature = 0;
static int32_t s_last_humidity = 0;
static lv_obj_t *s_last_environment_screen = NULL; // 上一次操作过的温湿度页面对象指针，用于检测页面重建

/** @brief 对浮点数进行四舍五入取整 */
static int32_t UiSensorView_RoundToInt(float value)
{
    return (value >= 0.0f) ? (int32_t)(value + 0.5f) : (int32_t)(value - 0.5f);
}

/** @brief 对整数进行进行范围限制 */
static int32_t UiSensorView_Clamp(int32_t value, int32_t min_value, int32_t max_value)
{
    if (value < min_value)
    {
        return min_value;
    }
    if (value > max_value)
    {
        return max_value;
    }

    return value;
}

/** @brief 刷新首页 Arc 与温湿度页面；仅更新数值发生变化的控件 */
void UiSensorView_UpdateEnvironment(float temperature_c, float humidity_percent)
{
    /* 限制数据范围并判断是否需要更新 */
    int32_t temperature = UiSensorView_Clamp(UiSensorView_RoundToInt(temperature_c), UI_SENSOR_TEMP_MIN_C, UI_SENSOR_TEMP_MAX_C);
    int32_t humidity = UiSensorView_Clamp(UiSensorView_RoundToInt(humidity_percent), UI_SENSOR_HUMIDITY_MIN_PCT, UI_SENSOR_HUMIDITY_MAX_PCT);
    bool values_changed = (s_values_valid == false) ||
                          (temperature != s_last_temperature) ||
                          (humidity != s_last_humidity);
    bool environment_page_created = (ui_Environment != NULL) &&
                                    (ui_Environment != s_last_environment_screen);

    if (ui_Environment == NULL)
    {
        s_last_environment_screen = NULL;
    }

    /* 更新首页 Arc */
    if (ui_TemperatureArc != NULL)
    {
        if (s_home_ranges_configured == false)
        {
            lv_arc_set_range(ui_TemperatureArc, UI_SENSOR_TEMP_MIN_C, UI_SENSOR_TEMP_MAX_C); /* 配置温度 Arc 范围 */
        }
        if (values_changed || (s_home_ranges_configured == false))
        {
            lv_arc_set_value(ui_TemperatureArc, temperature); /* 更新温度 Arc 值 */
        }
    }

    if (ui_HumidityArc != NULL)
    {
        if (s_home_ranges_configured == false)
        {
            lv_arc_set_range(ui_HumidityArc, UI_SENSOR_HUMIDITY_MIN_PCT, UI_SENSOR_HUMIDITY_MAX_PCT); /* 配置湿度 Arc 范围 */
        }
        if (values_changed || (s_home_ranges_configured == false))
        {
            lv_arc_set_value(ui_HumidityArc, humidity); /* 更新湿度 Arc 值 */
        }
    }

    if ((ui_TemperatureArc != NULL) && (ui_HumidityArc != NULL))
    {
        s_home_ranges_configured = true;
    }

    /* 更新温湿度页面 */
    if ((ui_Environment != NULL) && (ui_TemperatureBar != NULL) && (ui_HumidityBar != NULL) &&
        (ui_TemperatureLabel != NULL) && (ui_HumidityLabel != NULL))
    {
        if (environment_page_created == true)
        {
            lv_bar_set_range(ui_TemperatureBar, UI_SENSOR_TEMP_MIN_C, UI_SENSOR_TEMP_MAX_C);          /* 配置温度 Bar 范围 */
            lv_bar_set_start_value(ui_TemperatureBar, UI_SENSOR_TEMP_MIN_C, LV_ANIM_OFF);             /* 配置温度 Bar 初始值 */
            lv_bar_set_range(ui_HumidityBar, UI_SENSOR_HUMIDITY_MIN_PCT, UI_SENSOR_HUMIDITY_MAX_PCT); /* 配置湿度 Bar 范围 */
            lv_bar_set_start_value(ui_HumidityBar, UI_SENSOR_HUMIDITY_MIN_PCT, LV_ANIM_OFF);          /* 配置湿度 Bar 初始值 */
        }

        if (values_changed || (environment_page_created == true))
        {
            lv_bar_set_value(ui_TemperatureBar, temperature, LV_ANIM_OFF);       /* 更新温度 Bar 值 */
            lv_bar_set_value(ui_HumidityBar, humidity, LV_ANIM_OFF);             /* 更新湿度 Bar 值 */
            lv_label_set_text_fmt(ui_TemperatureLabel, "%d℃", (int)temperature); /* 更新温度标签文本 */
            lv_label_set_text_fmt(ui_HumidityLabel, "%d%%", (int)humidity);      /* 更新湿度标签文本 */
        }

        s_last_environment_screen = ui_Environment;
    }

    s_last_temperature = temperature;
    s_last_humidity = humidity;
    s_values_valid = true;
}
