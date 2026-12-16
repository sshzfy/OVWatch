#ifndef __UI_VIEW_H__
#define __UI_VIEW_H__

/* 视图业务聚合头。
 *
 * 实现按页面拆分为五个文件：
 *   ui_sensor_view.c   环境页温湿度、气压与首页 Arc
 *   ui_clock_view.c    首页时间、时钟页日期编辑器与确认写入
 *   ui_config_view.c   设置页回显、设置项写入、熄屏状态机转发
 *   ui_info_view.c     详细信息页系统状态
 *   ui_touchcal_view.c 触摸校准页业务
 *
 * 调用方只包含本头文件即可，不需要知道实现落在哪个文件。
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 传感器页 ================ */
    void UiSensorView_UpdateTemperatureHumidity(float temperature_c, float humidity_percent);
    void UiSensorView_UpdateBarometer(float barometer_pressure_pa);
    void UiSensorView_LoadEnvironmentPage(void);
    void UiSensorView_LoadHomePage(void);

    /* ================ 首页时间 ================ */
    void UiHomeView_UpdateTime(void);
    void UiHomeView_Load(void);

    /* ================ 时钟页日期设置 ================ */

#define UI_CLOCK_YEAR_BASE 2026U
#define UI_CLOCK_YEAR_COUNT 5U

    bool UiClockDateView_TimeIsValid(uint8_t hours, uint8_t minutes, uint8_t seconds);
    bool UiClockDateView_DateIsValid(uint16_t year, uint8_t month, uint8_t day);
    uint8_t UiClockDateView_DaysInMonth(uint16_t year, uint8_t month);
    uint8_t UiClockDateView_WeekDay(uint16_t year, uint8_t month, uint8_t day);
    void UiClockDateConfirm_SetResult(bool success);
    void UiClockDateView_LoadClockDateEditor(void);
    void UiClockView_ConfirmFromRollers(void);

    /* ================ 设置页（Config）状态 ================ */

    void UiConfigView_Load(void);
    void UiConfigView_SetBrightness(uint8_t percent);
    void UiConfigView_SetTimeoutIndex(uint8_t index);
    void UiConfigView_SetWristWake(bool enabled);
    void UiConfigView_SetAlwaysOn(bool enabled);

    /* ================ 详细信息页系统状态 ================ */

    void UiInfoView_Update(void);
    void UiInfoView_Load(void);

    /* ================ 预留页面操作接口 ================
     * Timer / Heartrate / Compass 的业务尚未接入，这里只保留接口位置，不提供空实现。
     * 接入时在对应 view 文件实现，并在 ui_navigation.c 页面表的 on_enter/on_exit/on_tick 中绑定：
     *   Timer:     UiTimerView_Load(), UiTimerView_Tick()
     *   Heartrate: UiHeartrateView_Start(), UiHeartrateView_Stop(), UiHeartrateView_Tick()
     *   Compass:   UiCompassView_Start(), UiCompassView_Stop(), UiCompassView_Tick()
     */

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
