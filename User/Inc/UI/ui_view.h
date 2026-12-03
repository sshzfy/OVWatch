#ifndef __UI_VIEW_H__
#define __UI_VIEW_H__

#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

    void UiSensorView_UpdateTemperatureHumidity(float temperature_c, float humidity_percent);
    void UiSensorView_UpdateBarometer(float barometer_pressure_pa);

    void UiView_UpdateTime(void);
    void UiSensorView_LoadEnvironmentPage(void);
    void UiView_LoadClockEditor(void);

#ifdef __cplusplus
}
#endif

#endif /* __UI_VIEW_H__ */
