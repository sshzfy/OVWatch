#include "ui_view.h"

#include "lvgl/lvgl.h"
#include "lcd.h"
#include "screens/ui_Config.h"
#include "screens/ui_Environment.h"
#include "screens/ui_Home.h"
#include "screens/ui_Clock.h"
#include "rtc.h"
#include "touch.h"
#include "ui_navigation.h"

#include <stdbool.h>
#include <stdint.h>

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

static bool s_temperature_humidity_valid = false;                // 温湿度是否有效
static bool s_barometer_valid = false;                           // 气压是否有效
static int32_t s_last_temperature = 0;                           // 最新温度值
static int32_t s_last_humidity = 0;                              // 最新湿度值
static int32_t s_last_barometer = 0;                             // 最新气压值
static lv_obj_t *s_last_home_screen = NULL;                      // 最新首页指针
static lv_obj_t *s_last_environment_temperature_humidity = NULL; // 最新温湿度环境页指针
static lv_obj_t *s_last_environment_barometer = NULL;            // 最新气压环境页指针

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

/* ================ 心率页业务 ================ */

#define UI_SENSOR_HEARTRATE_MIN_BPM 0
#define UI_SENSOR_HEARTRATE_MAX_BPM 160 // 心率范围：0-160 BPM

void UiSensorView_UpdateHeartrate(float heartrate_bpm)
{
}

/* ================ 时钟页业务 ================ */

static const char *s_week_days[] = {"Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat.", "Sun."};
static const uint8_t s_days[12] = {31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U};

static uint8_t s_last_time_hour = 0xFFU;   // 上次刷新的小时
static uint8_t s_last_time_minute = 0xFFU; // 上次刷新的分钟
static uint8_t s_last_date_year = 0xFFU;   // 上次刷新的年份
static uint8_t s_last_date_month = 0xFFU;  // 上次刷新的月份
static uint8_t s_last_date_day = 0xFFU;    // 上次刷新的日期

/** @brief 更新首页时间显示控件 */
void UiHomeView_UpdateTime(void)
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

/** @brief 判断 24 小时制时间是否合法 */
bool UiClockDateView_TimeIsValid(uint8_t hours, uint8_t minutes, uint8_t seconds)
{
    return (hours < 24U) && (minutes < 60U) && (seconds < 60U);
}

/** @brief 判断公历年份是否为闰年 */
static bool UiClockDateView_IsLeapYear(uint16_t year)
{
    if ((year % 400U) == 0U)
    {
        return true;
    }
    if ((year % 100U) == 0U)
    {
        return false;
    }

    return (year % 4U) == 0U;
}

/** @brief 取公历某月天数，month 为 1-12 */
uint8_t UiClockDateView_DaysInMonth(uint16_t year, uint8_t month)
{
    if ((month < 1U) || (month > 12U))
    {
        return 0U;
    }
    if ((month == 2U) && (UiClockDateView_IsLeapYear(year) == true))
    {
        return 29U;
    }

    return s_days[month - 1U];
}

/** @brief 判断公历日期是否合法（含闰年与月份天数校验），年份为完整年份如 2026 */
bool UiClockDateView_DateIsValid(uint16_t year, uint8_t month, uint8_t day)
{
    uint8_t days_in_month;

    if ((year < 2000U) || (year > 2099U))
    {
        return false;
    }
    if (day == 0U)
    {
        return false;
    }

    days_in_month = UiClockDateView_DaysInMonth(year, month);

    return (days_in_month != 0U) && (day <= days_in_month);
}

/** @brief 由公历日期推算 RTC 星期字段（1=Monday … 7=Sunday）
 *         用 Sakamoto 算法，保证星期与年月日自洽
 */
uint8_t UiClockDateView_WeekDay(uint16_t year, uint8_t month, uint8_t day)
{
    static const uint8_t s_offset[12] = {0U, 3U, 2U, 5U, 0U, 3U, 5U, 1U, 4U, 6U, 2U, 4U};
    uint32_t y = (uint32_t)year;
    uint32_t weekday;

    if (month < 3U)
    {
        y--;
    }

    weekday = (y + (y / 4U) - (y / 100U) + (y / 400U) +
               (uint32_t)s_offset[month - 1U] + (uint32_t)day) %
              7U;

    return (weekday == 0U) ? (uint8_t)RTC_WEEKDAY_SUNDAY : (uint8_t)weekday;
}

/** @brief 加载当前 RTC 时间与日期到编辑器 */
void UiClockDateView_LoadClockDateEditor(void)
{
    RTC_TimeTypeDef rtc_time = {0};
    RTC_DateTypeDef rtc_date = {0};
    uint16_t full_year;
    uint8_t days_in_month; // 该月份的天数

    if ((ui_Hour24Roller == NULL) || (ui_MinRoller == NULL) || (ui_SecRoller == NULL))
    {
        return;
    }
    if ((ui_YearRoller == NULL) || (ui_MonthRoller == NULL) || (ui_DayRoller == NULL))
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

    lv_roller_set_selected(ui_Hour24Roller, rtc_time.Hours, LV_ANIM_OFF);
    lv_roller_set_selected(ui_MinRoller, rtc_time.Minutes, LV_ANIM_OFF);
    lv_roller_set_selected(ui_SecRoller, rtc_time.Seconds, LV_ANIM_OFF);

    /* RTC 年份寄存器为 0-99，以 2000 年为基准 */
    full_year = (uint16_t)(2000U + rtc_date.Year);

    /* 年滚轮只覆盖 UI_CLOCK_YEAR_BASE..+COUNT-1，越界时钳位避免减法下溢 */
    if (full_year < UI_CLOCK_YEAR_BASE)
    {
        full_year = UI_CLOCK_YEAR_BASE;
    }
    else if (full_year >= (UI_CLOCK_YEAR_BASE + UI_CLOCK_YEAR_COUNT))
    {
        full_year = UI_CLOCK_YEAR_BASE + UI_CLOCK_YEAR_COUNT - 1U;
    }

    lv_roller_set_selected(ui_YearRoller, (uint16_t)(full_year - UI_CLOCK_YEAR_BASE), LV_ANIM_OFF);
    lv_roller_set_selected(ui_MonthRoller, (uint16_t)(rtc_date.Month - 1U), LV_ANIM_OFF);

    days_in_month = UiClockDateView_DaysInMonth(full_year, rtc_date.Month);
    if ((days_in_month != 0U) && (rtc_date.Date > days_in_month))
    {
        lv_roller_set_selected(ui_DayRoller, (uint16_t)(days_in_month - 1U), LV_ANIM_OFF);
    }
    else if (rtc_date.Date >= 1U)
    {
        lv_roller_set_selected(ui_DayRoller, (uint16_t)(rtc_date.Date - 1U), LV_ANIM_OFF);
    }
}

/** @brief 设置确认按钮的结果反馈（true=成功绿色，false=失败红色） */
void UiClockDateConfirm_SetResult(bool success)
{
    if (ui_ConfirmButton == NULL)
    {
        return;
    }

    lv_obj_set_style_bg_color(ui_ConfirmButton,
                              lv_color_hex(success ? 0x2E7D32U : 0xC62828U),
                              (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}

/* ================ 设置页业务 ================ */

#define UI_CONFIG_DEFAULT_BRIGHTNESS 100U  // 与 TASK_INIT_BACKLIGHT_PERCENT 保持一致
#define UI_CONFIG_DEFAULT_TIMEOUT_INDEX 2U // 0=5s 1=10s 2=15s 3=30s 4=60s

static const uint32_t s_config_timeout_seconds[UI_CONFIG_TIMEOUT_COUNT] = {5U, 10U, 15U, 30U, 60U}; // 亮屏时间档位
static uint8_t s_config_brightness = UI_CONFIG_DEFAULT_BRIGHTNESS;                                  // 当前亮度百分比
static uint8_t s_config_timeout_index = UI_CONFIG_DEFAULT_TIMEOUT_INDEX;                            // 当前亮屏时间档位
static bool s_config_always_on = false;                                                             // 屏幕常亮
static bool s_config_wrist_wake = false;                                                            // 抬腕亮屏（本轮仅保存开关值）
static bool s_screen_on = true;                                                                     // 屏幕当前是否点亮
static bool s_wake_touch_active = false;                                                            // 唤醒后的接触是否仍在拦截手势
static uint8_t s_released_samples = 0U;                                                             // 连续松手采样计数
static uint32_t s_last_activity_ms = 0U;                                                            // 最近一次触摸活动时间（lv_tick_get 毫秒）

/** @brief 把内存中的设置值回显到设置页控件 */
void UiConfigView_Load(void)
{
    if (ui_Config == NULL)
    {
        return;
    }

    if (ui_Slider1 != NULL)
    {
        lv_slider_set_range(ui_Slider1, UI_CONFIG_BRIGHTNESS_MIN, UI_CONFIG_BRIGHTNESS_MAX);
        lv_slider_set_value(ui_Slider1, s_config_brightness, LV_ANIM_OFF);
    }
    if (ui_ConfigLabel4 != NULL)
    {
        lv_label_set_text_fmt(ui_ConfigLabel4, "%d%%", (int)s_config_brightness);
    }
    if (ui_ConfigDropdown0 != NULL)
    {
        lv_dropdown_set_selected(ui_ConfigDropdown0, s_config_timeout_index);
    }
    if (ui_ConfigSwitch0 != NULL)
    {
        if (s_config_wrist_wake == true)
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
        if (s_config_always_on == true)
        {
            lv_obj_add_state(ui_ConfigSwitch1, LV_STATE_CHECKED);
        }
        else
        {
            lv_obj_clear_state(ui_ConfigSwitch1, LV_STATE_CHECKED);
        }
    }
}

/** @brief 设置亮度：屏幕点亮时立即应用到背光，并同步百分比标签 */
void UiConfigView_SetBrightness(uint8_t percent)
{
    if (percent < UI_CONFIG_BRIGHTNESS_MIN)
    {
        percent = UI_CONFIG_BRIGHTNESS_MIN;
    }
    if (percent > UI_CONFIG_BRIGHTNESS_MAX)
    {
        percent = UI_CONFIG_BRIGHTNESS_MAX;
    }

    s_config_brightness = percent;

    if (s_screen_on == true)
    {
        Lcd_SetBacklightPercent(s_config_brightness);
    }

    if (ui_ConfigLabel4 != NULL)
    {
        lv_label_set_text_fmt(ui_ConfigLabel4, "%d%%", (int)s_config_brightness);
    }
}

/** @brief 设置亮屏时间档位，索引越界时回落到默认档位 */
void UiConfigView_SetTimeoutIndex(uint8_t index)
{
    if (index >= UI_CONFIG_TIMEOUT_COUNT)
    {
        index = UI_CONFIG_DEFAULT_TIMEOUT_INDEX;
    }

    s_config_timeout_index = index;
}

/** @brief 设置抬腕亮屏开关；本轮只保存值，运动判定接入后再消费 */
void UiConfigView_SetWristWake(bool enabled)
{
    s_config_wrist_wake = enabled;
}

/** @brief 设置屏幕常亮；从熄屏状态打开时立即点亮，关闭时重置计时避免立刻熄屏 */
void UiConfigView_SetAlwaysOn(bool enabled)
{
    s_config_always_on = enabled;

    if (enabled == true)
    {
        if (s_screen_on == false)
        {
            s_screen_on = true;
            Lcd_SetBacklightPercent(s_config_brightness);
        }
    }
    else
    {
        s_last_activity_ms = lv_tick_get(); // 重置计时，避免立刻熄屏
    }
}

uint8_t UiConfigView_GetBrightness(void)
{
    return s_config_brightness;
}

bool UiConfigView_GetAlwaysOn(void)
{
    return s_config_always_on;
}

uint32_t UiConfigView_GetTimeoutMs(void)
{
    return s_config_timeout_seconds[s_config_timeout_index] * 1000U;
}

/* ---------------- 屏幕超时与唤醒 ---------------- */

/** @brief 初始化熄屏状态机，并应用当前亮度 */
void UiConfigView_Init(void)
{
    s_screen_on = true;
    s_wake_touch_active = false;
    s_released_samples = 0U;
    s_last_activity_ms = lv_tick_get();
    Lcd_SetBacklightPercent(s_config_brightness);
}

/** @brief 每轮显示循环调用：处理熄屏超时与触摸唤醒
 *  @param touched 本轮触摸是否处于按下状态
 *  @return true 表示本轮刚从熄屏状态被触摸唤醒
 */
bool UiConfigView_Tick(bool touched)
{
    bool wake = false;
    uint32_t now_ms = lv_tick_get();

    /* 校准期间用户可能长时间不操作，强制保持亮屏；校准层自己拦截输入 */
    if (Touch_CalIsActive() == true)
    {
        s_last_activity_ms = now_ms;
        s_wake_touch_active = false;
        s_released_samples = 2U;
        return false;
    }

    if (touched == true)
    {
        s_last_activity_ms = now_ms;
        s_released_samples = 0U;

        if (s_screen_on == false)
        {
            s_screen_on = true;
            s_wake_touch_active = true;
            Lcd_SetBacklightPercent(s_config_brightness);
            wake = true;
        }
    }
    else
    {
        /* 连续两帧松手才解除手势拦截：CST816 的滑动手势可能在松手帧才上报 */
        if (s_released_samples < 2U)
        {
            s_released_samples++;
        }
        else
        {
            s_wake_touch_active = false;
        }

        if ((s_screen_on == true) && (s_config_always_on == false) &&
            ((uint32_t)(now_ms - s_last_activity_ms) >= UiConfigView_GetTimeoutMs()))
        {
            s_screen_on = false;
            Lcd_SetBacklightPercent(0U);
        }
    }

    return wake;
}

/** @brief 唤醒接触尚未完全结束时返回 true，调用方应丢弃本轮手势 */
bool UiConfigView_ShouldIgnoreGesture(void)
{
    return s_wake_touch_active;
}

bool UiConfigView_IsScreenOn(void)
{
    return s_screen_on;
}

/* ---------------- 触摸校准页业务 ---------------- */

/* ui_TouchCal.c 中定义；此处只需判断页面是否创建成功，避免引入其头文件 */
extern lv_obj_t *ui_TouchCal;

static bool s_touch_cal_completed = false; // 本次校准是否已完成

static UiTouchCalView_ProgressHandler_t s_touch_cal_progress_handler = NULL; // 进度更新回调
static UiTouchCalView_CompleteHandler_t s_touch_cal_complete_handler = NULL; // 校准完成回调

/** @brief 重置校准进度计数 */
void UiTouchCalView_ResetPage(void)
{
    s_touch_cal_completed = false;

    if (s_touch_cal_progress_handler != NULL)
    {
        s_touch_cal_progress_handler(0U);
    }
}

/** @brief 记录一个校准点并推进进度
 *  @return false 表示本次点击被忽略（未激活、已完成、坐标非法）
 */
bool UiTouchCalView_AddPoint(int32_t screen_x, int32_t screen_y, bool *completed)
{
    uint8_t progress;

    if (completed != NULL)
    {
        *completed = false;
    }

    if ((Touch_CalIsActive() == false) || (s_touch_cal_completed == true))
    {
        return false;
    }
    if ((screen_x < 0) || (screen_y < 0))
    {
        return false;
    }

    progress = Touch_CalAddPoint((uint16_t)screen_x, (uint16_t)screen_y);

    if (s_touch_cal_progress_handler != NULL)
    {
        s_touch_cal_progress_handler(progress);
    }

    if (progress < TOUCH_CAL_TAP_COUNT)
    {
        return true;
    }

    s_touch_cal_completed = true;

    if (completed != NULL)
    {
        *completed = true;
    }

    return true;
}

/** @brief 开始一次新校准；Begin 内部会清除旧 EEPROM 参数 */
bool UiTouchCalView_Start(void)
{
    if (Touch_CalIsActive() == true)
    {
        return false;
    }

    Touch_CalBegin();
    UiTouchCalView_ResetPage();
    UiNavigation_GoTo(UI_PAGE_TOUCH_CALIBRATION);

    if (ui_TouchCal == NULL)
    {
        Touch_CalEnd();
        return false;
    }

    return true;
}

/** @brief 页面销毁前结束校准并清理状态 */
void UiTouchCalView_Deinit(void)
{
    Touch_CalEnd();
    s_touch_cal_completed = false;
}

/** @brief 注册校准完成后的返回动作 */
void UiTouchCalView_SetCompleteHandler(UiTouchCalView_CompleteHandler_t handler)
{
    s_touch_cal_complete_handler = handler;
}

/** @brief 注册进度更新回调 */
void UiTouchCalView_SetProgressHandler(UiTouchCalView_ProgressHandler_t handler)
{
    s_touch_cal_progress_handler = handler;
}

/** @brief 供 ui_TouchCal.c 在完成延时后调用，执行返回动作 */
void UiTouchCalView_NotifyComplete(void)
{
    s_touch_cal_completed = false;
    Touch_CalEnd();

    if (s_touch_cal_complete_handler != NULL)
    {
        s_touch_cal_complete_handler();
    }
}
