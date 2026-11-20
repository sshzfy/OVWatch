#ifndef __DELAY_H__
#define __DELAY_H__

#include "stm32f4xx_hal.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

    void DWT_Init(void);
    void delay_us(uint32_t us);

#ifdef __cplusplus
}
#endif

#endif /* __DELAY_H__ */
