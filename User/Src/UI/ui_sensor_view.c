#include "ui_view.h"

#include "lvgl/lvgl.h"
#include "screens/ui_Environment.h"
#include "screens/ui_Home.h"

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
static lv_obj_t *s_last_home_screen = NULL;       // 最新首页指针

/* 需要重绘的环境页区域 */
#define UI_SENSOR_REPAINT_TEMP_HUM (1U << 0)
#define UI_SENSOR_REPAINT_BAROMETER (1U << 1)
#define UI_SENSOR_REPAINT_ALL (UI_SENSOR_REPAINT_TEMP_HUM | UI_SENSOR_REPAINT_BAROMETER)

/** @brief 刷新环境页指定的区域
 *  @param parts 要刷新的区域位掩码；为 0 时只重设 range/start
 *  @note 这是温湿度与气压唯一的绘制入口，避免三处重复代码
 */
static void UiSensorView_RepaintEnvironmentPage(uint8_t parts)
{
    if (ui_Environment == NULL)
    {
        return;
    }

    if ((s_temperature_humidity_valid == true) &&
        (ui_TemperatureBar != NULL) && (ui_HumidityBar != NULL) &&
        (ui_TemperatureLabel != NULL) && (ui_HumidityLabel != NULL))
    {
        if (parts == 0U)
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

    if ((s_barometer_valid == true) && (ui_BarometerBar != NULL) && (ui_BarometerLabel != NULL))
    {
        if (parts == 0U)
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

/** @brief 首页温湿度相关控件是否都已创建 */
static bool UiSensorView_HomeControlsReady(void)
{
    return (ui_Home != NULL) &&
           (ui_TemperatureArc != NULL) && (ui_HumidityArc != NULL) &&
           (ui_TemperatureLabel0 != NULL) && (ui_HumidityLabel0 != NULL);
}

/** @brief 刷新首页温湿度 Arc 和文本
 *  @param set_range 是否重设 Arc 范围（首次刷新或页面重建时）
 *  @param set_values 是否写入温度/湿度值
 *  @param temperature 温度值
 *  @param humidity 湿度值
 */
static void UiSensorView_RepaintHomePage(bool set_range, bool set_values, int32_t temperature, int32_t humidity)
{
    if (UiSensorView_HomeControlsReady() == false)
    {
        return;
    }

    if (set_range == true)
    {
        lv_arc_set_range(ui_TemperatureArc, UI_SENSOR_TEMP_MIN_C, UI_SENSOR_TEMP_MAX_C);
        lv_arc_set_range(ui_HumidityArc, UI_SENSOR_HUMIDITY_MIN_PCT, UI_SENSOR_HUMIDITY_MAX_PCT);
    }

    if (set_values == true)
    {
        lv_arc_set_value(ui_TemperatureArc, temperature);
        lv_arc_set_value(ui_HumidityArc, humidity);
        lv_label_set_text_fmt(ui_TemperatureLabel0, "%d℃", (int)temperature);
        lv_label_set_text_fmt(ui_HumidityLabel0, "%d%%", (int)humidity);
    }

    s_last_home_screen = ui_Home;
}

/** @brief 刷新温湿度相关控件 */
void UiSensorView_UpdateTemperatureHumidity(float temperature_c, float humidity_percent)
{
    int32_t temperature = UiSensorView_Clamp(UiSensorView_RoundToInt(temperature_c),
                                             UI_SENSOR_TEMP_MIN_C, UI_SENSOR_TEMP_MAX_C);
    int32_t humidity = UiSensorView_Clamp(UiSensorView_RoundToInt(humidity_percent),
                                          UI_SENSOR_HUMIDITY_MIN_PCT, UI_SENSOR_HUMIDITY_MAX_PCT);
    bool values_changed = (s_temperature_humidity_valid == false) ||
                          (temperature != s_last_temperature) ||
                          (humidity != s_last_humidity);
    bool home_page_changed = (ui_Home != NULL) &&
                             (ui_Home != s_last_home_screen);
    bool environment_page_changed = (ui_Environment != NULL) &&
                                    (s_temperature_humidity_valid == false);

    if (ui_Home == NULL)
    {
        s_last_home_screen = NULL;
    }

    /* 更新首页温湿度 Arc 和文本 */
    if ((values_changed == true) || (home_page_changed == true))
    {
        UiSensorView_RepaintHomePage(home_page_changed, true, temperature, humidity);
    }

    s_last_temperature = temperature;
    s_last_humidity = humidity;
    s_temperature_humidity_valid = true;

    /* 只在数值真的变化时才重绘环境页的温湿度区域 */
    if ((values_changed == true) || (environment_page_changed == true))
    {
        UiSensorView_RepaintEnvironmentPage(UI_SENSOR_REPAINT_TEMP_HUM);
    }
}

/** @brief 刷新气压相关控件 */
void UiSensorView_UpdateBarometer(float barometer_pressure_pa)
{
    int32_t barometer = UiSensorView_Clamp(UiSensorView_RoundToInt(barometer_pressure_pa / UI_SENSOR_PA_PER_HPA),
                                           UI_SENSOR_BAROMETER_MIN_HPA, UI_SENSOR_BAROMETER_MAX_HPA);
    bool values_changed = (s_barometer_valid == false) || (barometer != s_last_barometer);

    s_last_barometer = barometer;
    s_barometer_valid = true;

    if (values_changed == true)
    {
        UiSensorView_RepaintEnvironmentPage(UI_SENSOR_REPAINT_BAROMETER);
    }
}

/** @brief 进入环境页时立即使用最近一次缓存刷新温湿度和气压控件 */
void UiSensorView_LoadEnvironmentPage(void)
{
    /* 先重设 range/start（parts 传 0），再按区域刷新数值 */
    UiSensorView_RepaintEnvironmentPage(0U);
    UiSensorView_RepaintEnvironmentPage(UI_SENSOR_REPAINT_ALL);
}

/** @brief 进入首页时从最近一次缓存的传感器数据强制重绘首页 Arc 和标签
 *  @note 重置缓存的屏幕指针，即使新页面复用了旧地址也会强制重绘。
 */
void UiSensorView_LoadHomePage(void)
{
    s_last_home_screen = NULL;

    if (s_temperature_humidity_valid == false)
    {
        return; /* 还没有传感器数据，等首次更新时绘制 */
    }

    UiSensorView_RepaintHomePage(true, true, s_last_temperature, s_last_humidity);
}
