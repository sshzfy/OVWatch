#ifndef __UI_NAVIGATION_H__
#define __UI_NAVIGATION_H__

#include "touch.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 页面编号 ================ */
    typedef enum
    {
        UI_PAGE_HOME = 0,          // 主屏幕
        UI_PAGE_SETTING,           // 功能菜单
        UI_PAGE_CLOCK,             // 时钟页面
        UI_PAGE_CALENDAR,          // 日历页面
        UI_PAGE_TIMER,             // 秒表页面
        UI_PAGE_ENVIRONMENT,       // 温湿度页面
        UI_PAGE_HEARTRATE,         // 心率页面
        UI_PAGE_COMPASS,           // 指南针页面
        UI_PAGE_CONFIG,            // 配置页面
        UI_PAGE_INFO,              // 信息页面
        UI_PAGE_TOUCH_CALIBRATION, // 触摸校准页面
        UI_PAGE_COUNT              // 页面数量，不是有效页面
    } UiPage_t;

    bool UiNavigation_GestureChangesPage(GestureID_t gesture);
    void UiNavigation_Init(void);
    void UiNavigation_GoTo(UiPage_t page);
    void UiNavigation_Back(void);
    void UiNavigation_GoToHome(void);
    void UiNavigation_HandleGesture(GestureID_t gesture);
    UiPage_t UiNavigation_GetCurrentPage(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_NAVIGATION_H */
