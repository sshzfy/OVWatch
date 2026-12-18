#ifndef __UI_CONFIG_VIEW_H__
#define __UI_CONFIG_VIEW_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

    /* ================ 设置页视图 ================ */

    void UiConfigView_Load(void);
    void UiConfigView_OnExit(void);
    bool UiConfigView_TakeSaveRequest(void);
    void UiConfigView_SetBrightness(uint8_t percent);
    void UiConfigView_SetTimeoutIndex(uint8_t index);
    void UiConfigView_SetWristWake(bool enabled);
    void UiConfigView_SetAlwaysOn(bool enabled);

#ifdef __cplusplus
}
#endif

#endif /* __UI_CONFIG_VIEW_H__ */
