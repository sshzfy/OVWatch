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

    /* ================ 页面生命周期状态 ================ */
    typedef enum
    {
        UI_PAGE_STATE_UNINIT = 0U,    // 未创建，screen == NULL
        UI_PAGE_STATE_READY,          // 已创建，可缓存
        UI_PAGE_STATE_ACTIVE,         // 当前显示
        UI_PAGE_STATE_LEAVING,        // 已离开，等待动画/宽限期结束
        UI_PAGE_STATE_DESTROY_PENDING // 等待下一次 Tick 销毁
    } UiPageState_t;

    bool UiNavigation_HandleGesture(GestureID_t gesture);
    void UiNavigation_Init(void);
    void UiNavigation_GoTo(UiPage_t page);
    void UiNavigation_Back(void);
    void UiNavigation_GoToHome(void);
    void UiNavigation_Tick(void);
    void UiNavigation_DestroyPage(UiPage_t page);
    void UiNavigation_DestroyAll(void);
    bool UiNavigation_ConsumeSaveRequest(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_NAVIGATION_H */
