#include "wdog.h"

#include "main.h"

#define WDOG_EN_PORT GPIOB
#define WDOG_EN_PIN GPIO_PIN_1

#define WDI_PORT GPIOB
#define WDI_PIN GPIO_PIN_2

/* ================ 看门狗控制 ================ */

void Wdog_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();

    GPIO_InitStruct.Pin = WDOG_EN_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(WDOG_EN_PORT, &GPIO_InitStruct);
    GPIO_InitStruct.Pin = WDI_PIN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(WDI_PORT, &GPIO_InitStruct);
}

void Wdog_Enable(void)
{
    HAL_GPIO_WritePin(WDOG_EN_PORT, WDOG_EN_PIN, GPIO_PIN_RESET);
}

void Wdog_Disable(void)
{
    HAL_GPIO_WritePin(WDOG_EN_PORT, WDOG_EN_PIN, GPIO_PIN_SET);
}

void Wdog_Feed(void)
{
    HAL_GPIO_TogglePin(WDI_PORT, WDI_PIN);
}
