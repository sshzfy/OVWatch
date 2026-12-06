#ifndef __UI_VIEW_H__
#define __UI_VIEW_H__

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 传感器页 ================ */
    void UiSensorView_UpdateTemperatureHumidity(float temperature_c, float humidity_percent);
    void UiSensorView_UpdateBarometer(float barometer_pressure_pa);

    void UiHomeView_UpdateTime(void);
    void UiSensorView_LoadEnvironmentPage(void);

    /* ================ 时钟页日期设置 ================ */

    /* 年滚轮当前选项为 26-30（两位年份），对应完整年份 2026-2030 */
#define UI_CLOCK_YEAR_BASE 2026U
#define UI_CLOCK_YEAR_COUNT 5U

    bool UiClockDateView_TimeIsValid(uint8_t hours, uint8_t minutes, uint8_t seconds);
    bool UiClockDateView_DateIsValid(uint16_t year, uint8_t month, uint8_t day);
    uint8_t UiClockDateView_DaysInMonth(uint16_t year, uint8_t month);
    uint8_t UiClockDateView_WeekDay(uint16_t year, uint8_t month, uint8_t day);
    void UiClockDateConfirm_SetResult(bool success);
    void UiClockDateView_LoadClockDateEditor(void);

    /* ================ 设置页（Config）状态 ================ */
    /* 本轮只保存在 RAM，重启恢复默认值；EEPROM 持久化后续重新规划 */

#define UI_CONFIG_TIMEOUT_COUNT 5U // 亮屏时间档位数量（5/10/15/30/60 秒）

#define UI_CONFIG_BRIGHTNESS_MIN 10U  // 亮度下限：0% 会与熄屏混淆
#define UI_CONFIG_BRIGHTNESS_MAX 100U // 亮度上限

    void UiConfigView_Load(void);
    void UiConfigView_SetBrightness(uint8_t percent);
    void UiConfigView_SetTimeoutIndex(uint8_t index);
    void UiConfigView_SetWristWake(bool enabled);
    void UiConfigView_SetAlwaysOn(bool enabled);

    uint8_t UiConfigView_GetBrightness(void);
    bool UiConfigView_GetAlwaysOn(void);
    uint32_t UiConfigView_GetTimeoutMs(void);

    /* ================ 屏幕超时与唤醒 ================ */

    void UiConfigView_Init(void);
    bool UiConfigView_Tick(bool touched);
    bool UiConfigView_ShouldIgnoreGesture(void);
    bool UiConfigView_IsScreenOn(void);

    /* ================ 触摸校准页业务 ================ */

    bool UiTouchCalView_Start(void);
    bool UiTouchCalView_AddPoint(int32_t screen_x, int32_t screen_y, bool *completed);
    void UiTouchCalView_ResetPage(void);
    void UiTouchCalView_Deinit(void);
    typedef void (*UiTouchCalView_CompleteHandler_t)(void);
    void UiTouchCalView_SetCompleteHandler(UiTouchCalView_CompleteHandler_t handler);
    typedef void (*UiTouchCalView_ProgressHandler_t)(uint8_t progress);
    void UiTouchCalView_SetProgressHandler(UiTouchCalView_ProgressHandler_t handler);
    void UiTouchCalView_NotifyComplete(void);

#ifdef __cplusplus
}
#endif

#endif /* __UI_VIEW_H__ */
