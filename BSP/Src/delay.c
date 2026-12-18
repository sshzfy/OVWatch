#include "delay.h"

#include "main.h"

#include <stdbool.h>

static volatile bool s_dwt_ready = false;

/* ================ DWT 计时初始化 ================ */

void DWT_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; // 使能调试使能寄存器
    DWT->CYCCNT = 0U;                               // 初始化周期计数器为 0
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;            // 使能周期计数器

    s_dwt_ready = ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) != 0U);
}

/* ================ 微秒延时 ================ */

/** @brief  延时指定微秒数
 *  @param us 微秒数
 *  @note   如果 DWT 计数器不可用，退化为有上限的忙等，保证不会死循环
 */
void delay_us(uint32_t us)
{
    uint32_t start_cycles; // 记录当前周期数
    uint32_t delay_cycles; // 计算目标周期数
    uint32_t guard;        // 用于循环退出的哨兵值

    if ((s_dwt_ready == false) || ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0U))
    {
        DWT_Init();
    }

    /* DWT 仍不可用，按 CPU 周期粗略忙等，不会死循环 */
    if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0U)
    {
        while (us-- > 0U)
        {
            for (volatile uint32_t i = 0U; i < 43U; i++)
            {
            }
        }
        return;
    }

    start_cycles = DWT->CYCCNT;
    delay_cycles = us * HAL_RCC_GetHCLKFreq() / 1000000U;

    /* guard 兜底：正常情况下靠 CYCCNT 差值退出 */
    for (guard = 0U; guard < (delay_cycles * 4U + 1000U); guard++)
    {
        if ((DWT->CYCCNT - start_cycles) >= delay_cycles)
        {
            break;
        }
    }
}
