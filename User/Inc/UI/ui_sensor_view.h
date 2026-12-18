#ifndef __UI_SENSOR_VIEW_H__
#define __UI_SENSOR_VIEW_H__

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 环境页视图 ================ */

    void UiSensorView_UpdateTemperatureHumidity(float temperature_c, float humidity_percent);
    void UiSensorView_UpdateBarometer(float barometer_pressure_pa);
    void UiSensorView_LoadEnvironmentPage(void);

#ifdef __cplusplus
}
#endif

#endif /* __UI_SENSOR_VIEW_H__ */
