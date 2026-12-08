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

#define UI_CLOCK_YEAR_BASE 2026U
#define UI_CLOCK_YEAR_COUNT 5U

    bool UiClockDateView_TimeIsValid(uint8_t hours, uint8_t minutes, uint8_t seconds);
    bool UiClockDateView_DateIsValid(uint16_t year, uint8_t month, uint8_t day);
    uint8_t UiClockDateView_DaysInMonth(uint16_t year, uint8_t month);
    uint8_t UiClockDateView_WeekDay(uint16_t year, uint8_t month, uint8_t day);
    void UiClockDateConfirm_SetResult(bool success);
    void UiClockDateView_LoadClockDateEditor(void);

    /* ================ 设置页（Config）状态 ================ */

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
