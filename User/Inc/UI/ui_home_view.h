#ifndef __UI_HOME_VIEW_H__
#define __UI_HOME_VIEW_H__

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 首页视图 ================ */

    void UiHomeView_UpdateTemperatureHumidity(float temperature_c, float humidity_percent);
    void UiHomeView_UpdateTime(void);
    void UiHomeView_Load(void);

#ifdef __cplusplus
}
#endif

#endif /* __UI_HOME_VIEW_H__ */
