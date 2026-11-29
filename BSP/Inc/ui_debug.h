#ifndef __UI_DEBUG_H__
#define __UI_DEBUG_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

    void UiDebug_ReportError(uint32_t code);
    void UiDebug_ClearError(void);
    void UiDebug_Process(void);

#ifdef __cplusplus
}
#endif

#endif /* __UI_DEBUG_H__ */
