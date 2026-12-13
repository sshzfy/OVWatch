#ifndef __APP_DISPLAY_H__
#define __APP_DISPLAY_H__

/* 显示电源状态机：熄屏超时、触摸唤醒、手势拦截窗口。
 *
 * 该模块不依赖 LVGL，计时基准用 FreeRTOS tick，因此可以在任何任务上下文调用。
 * UI 层只负责把背光值交给它，不再直接操作 LCD。
 */

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

    void AppDisplay_Init(void);
    void AppDisplay_SetBrightness(uint8_t percent);
    bool AppDisplay_Tick(bool touched);
    bool AppDisplay_ShouldIgnoreGesture(void);
    bool AppDisplay_IsScreenOn(void);
    void AppDisplay_Wake(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_DISPLAY_H__ */
