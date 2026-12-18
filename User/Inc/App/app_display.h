#ifndef __APP_DISPLAY_H__
#define __APP_DISPLAY_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

    void AppDisplay_Init(void);
    void AppDisplay_SetStayAwake(bool enabled);
    void AppDisplay_SetBrightness(uint8_t percent);
    bool AppDisplay_Tick(bool touched);
    bool AppDisplay_ShouldIgnoreGesture(void);
    bool AppDisplay_IsScreenOn(void);
    void AppDisplay_Wake(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_DISPLAY_H__ */
