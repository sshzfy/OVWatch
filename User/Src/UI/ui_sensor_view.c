#include "ui_sensor_view.h"

#include "app_sensor.h"

#include "lvgl/lvgl.h"
#include "screens/ui_Environment.h"

#include <stdbool.h>
#include <stdint.h>

/* ================ 数值换算辅助 ================ */

/** @brief 对浮点数进行四舍五入取整 */
static int32_t UiSensorView_RoundToInt(float value)
{
    return (value >= 0.0f) ? (int32_t)(value + 0.5f) : (int32_t)(value - 0.5f);
}

/** @brief 对整数进行范围限制 */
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

/* ================ 环境页业务 ================ */

#define UI_SENSOR_TEMP_MIN_C (-20)
#define UI_SENSOR_TEMP_MAX_C 60 // 温度范围：-20℃-60℃

#define UI_SENSOR_HUMIDITY_MIN_PCT 0
#define UI_SENSOR_HUMIDITY_MAX_PCT 100 // 湿度范围：0-100%

#define UI_SENSOR_PA_PER_HPA 100.0f // Pa 与 hPa 的换算系数
#define UI_SENSOR_BAROMETER_MIN_HPA 300
#define UI_SENSOR_BAROMETER_MAX_HPA 1100 // 气压范围：300-1100 hPa

static bool s_temperature_humidity_valid = false; // 温湿度是否有效
static bool s_barometer_valid = false;            // 气压是否有效
static int32_t s_last_temperature = 0;            // 最新温度值
static int32_t s_last_humidity = 0;               // 最新湿度值
static int32_t s_last_barometer = 0;              // 最新气压值

/* 需要重绘的环境页区域 */
#define UI_SENSOR_REPAINT_TEMP_HUM (1U << 0)                                             // 温湿度相关
#define UI_SENSOR_REPAINT_BAROMETER (1U << 1)                                            // 气压相关
#define UI_SENSOR_REPAINT_ALL (UI_SENSOR_REPAINT_TEMP_HUM | UI_SENSOR_REPAINT_BAROMETER) // 所有区域

/** @brief 刷新 Environment 页指定的区域
 *  @param reset_range 是否重设 parts 指定区域的 range/start（首次有效数据或进入页面时）
 *  @param parts 要刷新的区域位掩码；只写数值时不重设 range
 *  @note 这是温湿度与气压唯一的绘制入口，避免三处重复代码
 */
static void UiSensorView_RepaintEnvironmentPage(bool reset_range, uint8_t parts)
{
    if (ui_Environment == NULL)
    {
        return;
    }

    /* 温湿度相关 */
    if (s_temperature_humidity_valid == true)
    {
        if ((reset_range == true) && ((parts & UI_SENSOR_REPAINT_TEMP_HUM) != 0U))
        {
            lv_bar_set_range(ui_TemperatureBar, UI_SENSOR_TEMP_MIN_C, UI_SENSOR_TEMP_MAX_C);
            lv_bar_set_start_value(ui_TemperatureBar, UI_SENSOR_TEMP_MIN_C, LV_ANIM_OFF);
            lv_bar_set_range(ui_HumidityBar, UI_SENSOR_HUMIDITY_MIN_PCT, UI_SENSOR_HUMIDITY_MAX_PCT);
            lv_bar_set_start_value(ui_HumidityBar, UI_SENSOR_HUMIDITY_MIN_PCT, LV_ANIM_OFF);
        }

        if ((parts & UI_SENSOR_REPAINT_TEMP_HUM) != 0U)
        {
            lv_bar_set_value(ui_TemperatureBar, s_last_temperature, LV_ANIM_OFF);
            lv_bar_set_value(ui_HumidityBar, s_last_humidity, LV_ANIM_OFF);
            lv_label_set_text_fmt(ui_TemperatureLabel, "%d℃", (int)s_last_temperature);
            lv_label_set_text_fmt(ui_HumidityLabel, "%d%%", (int)s_last_humidity);
        }
    }

    /* 气压相关 */
    if (s_barometer_valid == true)
    {
        if ((reset_range == true) && ((parts & UI_SENSOR_REPAINT_BAROMETER) != 0U))
        {
            lv_bar_set_range(ui_BarometerBar, UI_SENSOR_BAROMETER_MIN_HPA, UI_SENSOR_BAROMETER_MAX_HPA);
            lv_bar_set_start_value(ui_BarometerBar, UI_SENSOR_BAROMETER_MIN_HPA, LV_ANIM_OFF);
        }

        if ((parts & UI_SENSOR_REPAINT_BAROMETER) != 0U)
        {
            lv_bar_set_value(ui_BarometerBar, s_last_barometer, LV_ANIM_OFF);
            lv_label_set_text_fmt(ui_BarometerLabel, "%d hPa", (int)s_last_barometer);
        }
    }
}

/** @brief 刷新 Environment 页的温湿度相关控件 */
static void UiSensorView_RefreshTemperatureHumidity(float temperature_c, float humidity_percent)
{
    int32_t temperature = UiSensorView_Clamp(UiSensorView_RoundToInt(temperature_c),
                                             UI_SENSOR_TEMP_MIN_C, UI_SENSOR_TEMP_MAX_C);
    int32_t humidity = UiSensorView_Clamp(UiSensorView_RoundToInt(humidity_percent),
                                          UI_SENSOR_HUMIDITY_MIN_PCT, UI_SENSOR_HUMIDITY_MAX_PCT);
    bool first_valid = (s_temperature_humidity_valid == false);
    bool values_changed = first_valid ||
                          (temperature != s_last_temperature) ||
                          (humidity != s_last_humidity);

    s_last_temperature = temperature;
    s_last_humidity = humidity;
    s_temperature_humidity_valid = true;

    /* 只在数值真的变化时才重绘 Environment 页的温湿度区域 */
    if (values_changed == true)
    {
        UiSensorView_RepaintEnvironmentPage(first_valid, UI_SENSOR_REPAINT_TEMP_HUM);
    }
}

/** @brief 刷新 Environment 页的气压相关控件 */
static void UiSensorView_RefreshBarometer(float barometer_pressure_pa)
{
    int32_t barometer = UiSensorView_Clamp(UiSensorView_RoundToInt(barometer_pressure_pa / UI_SENSOR_PA_PER_HPA),
                                           UI_SENSOR_BAROMETER_MIN_HPA, UI_SENSOR_BAROMETER_MAX_HPA);
    bool first_valid = (s_barometer_valid == false);
    bool values_changed = first_valid || (barometer != s_last_barometer);

    s_last_barometer = barometer;
    s_barometer_valid = true;

    if (values_changed == true)
    {
        UiSensorView_RepaintEnvironmentPage(first_valid, UI_SENSOR_REPAINT_BAROMETER);
    }
}

/** @brief 刷新 Environment 页温湿度和气压显示；由页面状态机在该页 ACTIVE 时调用 */
void UiSensorView_Tick(void)
{
    AppSensor_Snapshot_t snapshot;

    if (ui_Environment == NULL)
    {
        return;
    }

    AppSensor_Get(&snapshot);
    if (snapshot.environment_valid == true)
    {
        UiSensorView_RefreshTemperatureHumidity(snapshot.temperature, snapshot.humidity);
    }
    if (snapshot.barometer_valid == true)
    {
        UiSensorView_RefreshBarometer(snapshot.pressure_pa);
    }
}

/** @brief 进入环境页时重置缓存并立即从最新快照刷新温湿度和气压控件 */
void UiSensorView_LoadEnvironmentPage(void)
{
    if (ui_Environment == NULL)
    {
        return;
    }

    s_temperature_humidity_valid = false;
    s_barometer_valid = false;
    UiSensorView_Tick();
}
