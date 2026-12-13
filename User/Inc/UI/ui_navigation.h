#ifndef __UI_NAVIGATION_H__
#define __UI_NAVIGATION_H__

#include "input_types.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 页面编号 ================ */
    typedef enum
    {
        UI_PAGE_HOME = 0U,         // 主屏幕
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

    bool UiNavigation_HandleGesture(GestureID_t gesture);
    void UiNavigation_Init(void);
    void UiNavigation_GoTo(UiPage_t page);
    void UiNavigation_Back(void);
    void UiNavigation_GoToHome(void);

    /** @brief 销毁指定页面，释放其 LVGL 对象并清空屏幕指针
     *  @param page 要销毁的页面索引
     *  @note 为页面回收策略预留的入口。当前页面创建后常驻，
     *        接入回收时由导航层在合适的时机调用。
     */
    void UiNavigation_DestroyPage(UiPage_t page);
    bool UiNavigation_ConsumeSaveRequest(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_NAVIGATION_H */
