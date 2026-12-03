#include "ui_view.h"

#include "lvgl/lvgl.h"
#include "screens/ui_Environment.h"
#include "screens/ui_Home.h"
#include "screens/ui_Clock.h"
#include "rtc.h"

#include <stdbool.h>
#include <stdint.h>

#define UI_SENSOR_TEMP_MIN_C (-20)
#define UI_SENSOR_TEMP_MAX_C 60 // 温度范围：-20℃-60℃

#define UI_SENSOR_HUMIDITY_MIN_PCT 0
#define UI_SENSOR_HUMIDITY_MAX_PCT 100 // 湿度范围：0-100%

#define UI_SENSOR_HEARTRATE_MIN_BPM 0
#define UI_SENSOR_HEARTRATE_MAX_BPM 160 // 心率范围：0-160 BPM

#define UI_SENSOR_PA_PER_HPA 100.0f // Pa 与 hPa 的换算系数
#define UI_SENSOR_BAROMETER_MIN_HPA 300
#define UI_SENSOR_BAROMETER_MAX_HPA 1100 // 气压范围：300-1100 hPa

static bool s_temperature_humidity_valid = false;                // 温湿度是否有效
static bool s_barometer_valid = false;                           // 气压是否有效
static int32_t s_last_temperature = 0;                           // 最新温度值
static int32_t s_last_humidity = 0;                              // 最新湿度值
static int32_t s_last_barometer = 0;                             // 最新气压值
static lv_obj_t *s_last_home_screen = NULL;                      // 最新首页指针
static lv_obj_t *s_last_environment_temperature_humidity = NULL; // 最新温湿度环境页指针
static lv_obj_t *s_last_environment_barometer = NULL;            // 最新气压环境页指针

static uint8_t s_last_time_hour = 0xFFU;   // 上次刷新的小时
static uint8_t s_last_time_minute = 0xFFU; // 上次刷新的分钟
static uint8_t s_last_date_year = 0xFFU;   // 上次刷新的年份
static uint8_t s_last_date_month = 0xFFU;  // 上次刷新的月份
static uint8_t s_last_date_day = 0xFFU;    // 上次刷新的日期

const char *s_week_days[] = {"Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat.", "Sun."};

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
                                    (ui_Environment != s_last_environment_temperature_humidity);

    if (ui_Home == NULL)
    {
        s_last_home_screen = NULL;
    }

    /* 更新首页温湿度 Arc 和文本 */
    if ((ui_TemperatureArc != NULL) && (ui_HumidityArc != NULL) &&
        (ui_TemperatureLabel0 != NULL) && (ui_HumidityLabel0 != NULL))
    {
        if (home_page_changed == true)
        {
            lv_arc_set_range(ui_TemperatureArc, UI_SENSOR_TEMP_MIN_C, UI_SENSOR_TEMP_MAX_C);
            lv_arc_set_range(ui_HumidityArc, UI_SENSOR_HUMIDITY_MIN_PCT, UI_SENSOR_HUMIDITY_MAX_PCT);
        }

        if ((values_changed == true) || (home_page_changed == true))
        {
            lv_arc_set_value(ui_TemperatureArc, temperature);
            lv_arc_set_value(ui_HumidityArc, humidity);
            lv_label_set_text_fmt(ui_TemperatureLabel0, "%d℃", (int)temperature);
            lv_label_set_text_fmt(ui_HumidityLabel0, "%d%%", (int)humidity);
        }

        s_last_home_screen = ui_Home;
    }

    if (ui_Environment == NULL)
    {
        s_last_environment_temperature_humidity = NULL;
    }

    /* 更新环境页的温湿度 Bar 和文本 */
    if ((ui_Environment != NULL) && (ui_TemperatureBar != NULL) && (ui_HumidityBar != NULL) &&
        (ui_TemperatureLabel != NULL) && (ui_HumidityLabel != NULL))
    {
        if (environment_page_changed == true)
        {
            lv_bar_set_range(ui_TemperatureBar, UI_SENSOR_TEMP_MIN_C, UI_SENSOR_TEMP_MAX_C);
            lv_bar_set_start_value(ui_TemperatureBar, UI_SENSOR_TEMP_MIN_C, LV_ANIM_OFF);
            lv_bar_set_range(ui_HumidityBar, UI_SENSOR_HUMIDITY_MIN_PCT, UI_SENSOR_HUMIDITY_MAX_PCT);
            lv_bar_set_start_value(ui_HumidityBar, UI_SENSOR_HUMIDITY_MIN_PCT, LV_ANIM_OFF);
        }

        if ((values_changed == true) || (environment_page_changed == true))
        {
            lv_bar_set_value(ui_TemperatureBar, temperature, LV_ANIM_OFF);
            lv_bar_set_value(ui_HumidityBar, humidity, LV_ANIM_OFF);
            lv_label_set_text_fmt(ui_TemperatureLabel, "%d℃", (int)temperature);
            lv_label_set_text_fmt(ui_HumidityLabel, "%d%%", (int)humidity);
        }

        s_last_environment_temperature_humidity = ui_Environment;
    }

    s_last_temperature = temperature;
    s_last_humidity = humidity;
    s_temperature_humidity_valid = true;
}

/** @brief 刷新气压相关控件 */
void UiSensorView_UpdateBarometer(float barometer_pressure_pa)
{
    int32_t barometer = UiSensorView_Clamp(UiSensorView_RoundToInt(barometer_pressure_pa / UI_SENSOR_PA_PER_HPA),
                                           UI_SENSOR_BAROMETER_MIN_HPA, UI_SENSOR_BAROMETER_MAX_HPA);
    bool values_changed = (s_barometer_valid == false) ||
                          (barometer != s_last_barometer);
    bool environment_page_changed = (ui_Environment != NULL) &&
                                    (ui_Environment != s_last_environment_barometer);

    if (ui_Environment == NULL)
    {
        s_last_environment_barometer = NULL;
    }

    if ((ui_Environment != NULL) && (ui_BarometerBar != NULL) && (ui_BarometerLabel != NULL))
    {
        if (environment_page_changed == true)
        {
            lv_bar_set_range(ui_BarometerBar, UI_SENSOR_BAROMETER_MIN_HPA, UI_SENSOR_BAROMETER_MAX_HPA);
            lv_bar_set_start_value(ui_BarometerBar, UI_SENSOR_BAROMETER_MIN_HPA, LV_ANIM_OFF);
        }

        if ((values_changed == true) || (environment_page_changed == true))
        {
            lv_bar_set_value(ui_BarometerBar, barometer, LV_ANIM_OFF);
            lv_label_set_text_fmt(ui_BarometerLabel, "%d hPa", (int)barometer);
        }

        s_last_environment_barometer = ui_Environment;
    }

    s_last_barometer = barometer;
    s_barometer_valid = true;
}

/** @brief 进入环境页时立即使用最近一次缓存刷新温湿度和气压控件 */
void UiSensorView_LoadEnvironmentPage(void)
{
    if (ui_Environment == NULL)
    {
        return;
    }

    if ((s_temperature_humidity_valid == true) &&
        (ui_TemperatureBar != NULL) && (ui_HumidityBar != NULL) &&
        (ui_TemperatureLabel != NULL) && (ui_HumidityLabel != NULL))
    {
        lv_bar_set_range(ui_TemperatureBar, UI_SENSOR_TEMP_MIN_C, UI_SENSOR_TEMP_MAX_C);
        lv_bar_set_start_value(ui_TemperatureBar, UI_SENSOR_TEMP_MIN_C, LV_ANIM_OFF);
        lv_bar_set_range(ui_HumidityBar, UI_SENSOR_HUMIDITY_MIN_PCT, UI_SENSOR_HUMIDITY_MAX_PCT);
        lv_bar_set_start_value(ui_HumidityBar, UI_SENSOR_HUMIDITY_MIN_PCT, LV_ANIM_OFF);

        lv_bar_set_value(ui_TemperatureBar, s_last_temperature, LV_ANIM_OFF);
        lv_bar_set_value(ui_HumidityBar, s_last_humidity, LV_ANIM_OFF);
        lv_label_set_text_fmt(ui_TemperatureLabel, "%d℃", (int)s_last_temperature);
        lv_label_set_text_fmt(ui_HumidityLabel, "%d%%", (int)s_last_humidity);
        s_last_environment_temperature_humidity = ui_Environment;
    }

    if ((s_barometer_valid == true) && (ui_BarometerBar != NULL) && (ui_BarometerLabel != NULL))
    {
        lv_bar_set_range(ui_BarometerBar, UI_SENSOR_BAROMETER_MIN_HPA, UI_SENSOR_BAROMETER_MAX_HPA);
        lv_bar_set_start_value(ui_BarometerBar, UI_SENSOR_BAROMETER_MIN_HPA, LV_ANIM_OFF);
        lv_bar_set_value(ui_BarometerBar, s_last_barometer, LV_ANIM_OFF);
        lv_label_set_text_fmt(ui_BarometerLabel, "%d hPa", (int)s_last_barometer);
        s_last_environment_barometer = ui_Environment;
    }
}

void UiSensorView_UpdateHeartrate(float heartrate_bpm)
{
}

/** @brief 更新时间显示控件 */
void UiView_UpdateTime(void)
{
    RTC_TimeTypeDef rtc_time = {0};
    RTC_DateTypeDef rtc_date = {0};
    int32_t elapsed_time;

    if ((ui_Home == NULL) || (ui_TimeLabel == NULL) || (ui_DateLabel == NULL) || (ui_ElapsedtimeBar == NULL))
    {
        return;
    }

    if (HAL_RTC_GetTime(&hrtc, &rtc_time, RTC_FORMAT_BIN) != HAL_OK)
    {
        return;
    }
    if (HAL_RTC_GetDate(&hrtc, &rtc_date, RTC_FORMAT_BIN) != HAL_OK)
    {
        return;
    }

    if ((rtc_date.Year != s_last_date_year) ||
        (rtc_date.Month != s_last_date_month) ||
        (rtc_date.Date != s_last_date_day))
    {
        if ((rtc_date.WeekDay >= 1U) && (rtc_date.WeekDay <= 7U))
        {
            lv_label_set_text_fmt(ui_DateLabel, "%02d-%02d-%02d %s",
                                  rtc_date.Year, rtc_date.Month, rtc_date.Date,
                                  s_week_days[rtc_date.WeekDay - 1U]);
        }
        s_last_date_year = rtc_date.Year;
        s_last_date_month = rtc_date.Month;
        s_last_date_day = rtc_date.Date;
    }

    if ((rtc_time.Hours != s_last_time_hour) || (rtc_time.Minutes != s_last_time_minute))
    {
        lv_label_set_text_fmt(ui_TimeLabel, "%02d:%02d", rtc_time.Hours, rtc_time.Minutes);
        s_last_time_hour = rtc_time.Hours;
        s_last_time_minute = rtc_time.Minutes;

        elapsed_time = (int32_t)((rtc_time.Hours * 60U) + rtc_time.Minutes);
        lv_bar_set_value(ui_ElapsedtimeBar, elapsed_time, LV_ANIM_OFF);
    }
}

/** @brief 加载当前 RTC 时间到时间编辑器 */
void UiView_LoadClockEditor(void)
{
    RTC_TimeTypeDef rtc_time = {0};
    RTC_DateTypeDef rtc_date = {0};

    if ((ui_Hour24Roller == NULL) || (ui_MinRoller == NULL) || (ui_SecRoller == NULL))
    {
        return;
    }
    if (HAL_RTC_GetTime(&hrtc, &rtc_time, RTC_FORMAT_BIN) != HAL_OK)
    {
        return;
    }
    (void)HAL_RTC_GetDate(&hrtc, &rtc_date, RTC_FORMAT_BIN);

    lv_roller_set_selected(ui_Hour24Roller, rtc_time.Hours, LV_ANIM_OFF);
    lv_roller_set_selected(ui_MinRoller, rtc_time.Minutes, LV_ANIM_OFF);
    lv_roller_set_selected(ui_SecRoller, rtc_time.Seconds, LV_ANIM_OFF);
}
