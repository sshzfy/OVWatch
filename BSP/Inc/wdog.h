#ifndef __WDDOG_H__
#define __WDDOG_H__

#if defined(__cplusplus)
extern "C"
{
#endif

#include "main.h"

    void Wdog_Init(void);
    void Wdog_Enable(void);
    void Wdog_Disable(void);
    void Wdog_Feed(void);

#if defined(__cplusplus)
}
#endif

#endif /* __WDDOG_H__ */
