#include "ui_home_view.h"

#include "app_clock.h"
#include "app_sensor.h"

#include "lvgl/lvgl.h"
#include "screens/ui_Home.h"

#include <stdbool.h>
#include <stdint.h>

/* ================ 数值换算辅助 ================ */

/** @brief 对浮点数进行四舍五入取整 */
static int32_t UiHomeView_RoundToInt(float value)
{
    return (value >= 0.0f) ? (int32_t)(value + 0.5f) : (int32_t)(value - 0.5f);
}

/** @brief 对整数进行范围限制 */
static int32_t UiHomeView_Clamp(int32_t value, int32_t min_value, int32_t max_value)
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

/* ================ 首页时间显示 ================ */

static const char *s_week_days[] = {"Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat.", "Sun."};

static uint8_t s_last_time_hour = 0xFFU;   // 上次刷新的小时
static uint8_t s_last_time_minute = 0xFFU; // 上次刷新的分钟
static uint16_t s_last_date_year = 0xFFFFU; // 上次刷新的年份
static uint8_t s_last_date_month = 0xFFU;   // 上次刷新的月份
static uint8_t s_last_date_day = 0xFFU;     // 上次刷新的日期

/** @brief 更新首页时间显示控件 */
static void UiHomeView_RefreshTime(void)
{
    AppClockDate_t clockdate;
    int32_t elapsed_time;

    if (ui_Home == NULL)
    {
        return;
    }

    if (AppClockDate_Get(&clockdate) == false)
    {
        return;
    }

    if ((clockdate.year != s_last_date_year) ||
        (clockdate.month != s_last_date_month) ||
        (clockdate.day != s_last_date_day))
    {
        lv_label_set_text_fmt(ui_DateLabel, "%02d-%02d-%02d %s",
                              clockdate.year, clockdate.month, clockdate.day,
                              s_week_days[clockdate.week_day - 1U]);
        s_last_date_year = clockdate.year;
        s_last_date_month = clockdate.month;
        s_last_date_day = clockdate.day;
    }

    if ((clockdate.hours != s_last_time_hour) || (clockdate.minutes != s_last_time_minute))
    {
        lv_label_set_text_fmt(ui_TimeLabel, "%02d:%02d", clockdate.hours, clockdate.minutes);
        s_last_time_hour = clockdate.hours;
        s_last_time_minute = clockdate.minutes;

        elapsed_time = (int32_t)((clockdate.hours * 60U) + clockdate.minutes);
        lv_bar_set_value(ui_ElapsedtimeBar, elapsed_time, LV_ANIM_OFF);
    }
}

/* ================ 首页温湿度 Arc ================ */

#define UI_HOME_TEMP_MIN_C (-20)
#define UI_HOME_TEMP_MAX_C 60 // 温度范围：-20℃-60℃

#define UI_HOME_HUMIDITY_MIN_PCT 0
#define UI_HOME_HUMIDITY_MAX_PCT 100 // 湿度范围：0-100%

static bool s_temperature_humidity_valid = false; // 温湿度是否有效
static int32_t s_last_temperature = 0;            // 最新温度值
static int32_t s_last_humidity = 0;               // 最新湿度值

/** @brief 刷新 Home 页温湿度 Arc 和文本
 *  @param set_range 是否重设 Arc 范围（首次有效数据或页面重建回填时）
 *  @param temperature 温度值
 *  @param humidity 湿度值
 */
static void UiHomeView_RepaintTemperatureHumidity(bool set_range, int32_t temperature, int32_t humidity)
{
    if (set_range == true)
    {
        lv_arc_set_range(ui_TemperatureArc, UI_HOME_TEMP_MIN_C, UI_HOME_TEMP_MAX_C);
        lv_arc_set_range(ui_HumidityArc, UI_HOME_HUMIDITY_MIN_PCT, UI_HOME_HUMIDITY_MAX_PCT);
    }

    lv_arc_set_value(ui_TemperatureArc, temperature);
    lv_arc_set_value(ui_HumidityArc, humidity);
    lv_label_set_text_fmt(ui_TemperatureLabel0, "%d℃", (int)temperature);
    lv_label_set_text_fmt(ui_HumidityLabel0, "%d%%", (int)humidity);
}

/** @brief 刷新 Home 页温湿度 Arc 和标签
 *  @note 数值变化时才重绘；首次有效数据（或重建回填）时设置 Arc 范围
 */
static void UiHomeView_RefreshTemperatureHumidity(float temperature_c, float humidity_percent)
{
    int32_t temperature;
    int32_t humidity;
    bool first_valid;
    bool values_changed;

    if (ui_Home == NULL)
    {
        return;
    }

    temperature = UiHomeView_Clamp(UiHomeView_RoundToInt(temperature_c),
                                   UI_HOME_TEMP_MIN_C, UI_HOME_TEMP_MAX_C);
    humidity = UiHomeView_Clamp(UiHomeView_RoundToInt(humidity_percent),
                                UI_HOME_HUMIDITY_MIN_PCT, UI_HOME_HUMIDITY_MAX_PCT);
    first_valid = (s_temperature_humidity_valid == false);
    values_changed = first_valid ||
                     (temperature != s_last_temperature) ||
                     (humidity != s_last_humidity);

    s_last_temperature = temperature;
    s_last_humidity = humidity;
    s_temperature_humidity_valid = true;

    if (values_changed == true)
    {
        UiHomeView_RepaintTemperatureHumidity(first_valid, temperature, humidity);
    }
}

/* ================ 页面加载与刷新 ================ */

/** @brief 刷新首页时间与温湿度显示；由页面状态机在首页 ACTIVE 时调用 */
void UiHomeView_Tick(void)
{
    AppSensor_Snapshot_t snapshot;

    if (ui_Home == NULL)
    {
        return;
    }

    UiHomeView_RefreshTime();

    AppSensor_Get(&snapshot);
    if (snapshot.environment_valid == true)
    {
        UiHomeView_RefreshTemperatureHumidity(snapshot.temperature, snapshot.humidity);
    }
}

/** @brief 进入首页时重置时间/日期和温湿度缓存，并从当前时钟与最新快照回填
 *  @note 页面被销毁重建后控件指针可能复用，必须清空“上次值”缓存强制重绘；
 *        Home 常驻时一般无需重建回填，保留该入口作为兜底。
 */
void UiHomeView_Load(void)
{
    if (ui_Home == NULL)
    {
        return;
    }

    s_last_time_hour = 0xFFU;
    s_last_time_minute = 0xFFU;
    s_last_date_year = 0xFFFFU;
    s_last_date_month = 0xFFU;
    s_last_date_day = 0xFFU;
    s_temperature_humidity_valid = false;

    UiHomeView_Tick();
}
