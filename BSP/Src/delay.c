#include "delay.h"

#include "main.h"

void DWT_Init(void)
{
    if (!(CoreDebug->DEMCR & CoreDebug_DEMCR_TRCENA_Msk))
    {
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; // 使能跟踪
        DWT->CYCCNT = 0;                                // 清零计数器
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;            // 使能周期计数器
    }
}

/** @brief  延时指定微秒数
 *  @param us 微秒数
 */
void delay_us(uint32_t us)
{
    uint32_t start_cycles = DWT->CYCCNT;
    uint32_t delay_cycles = us * HAL_RCC_GetHCLKFreq() / 1000000; // 计算需要的时钟周期数
    while ((DWT->CYCCNT - start_cycles) < delay_cycles)
    {
        /* 忙等 */
    }
}
