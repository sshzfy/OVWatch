#include "debug.h"

#if DEBUG_UART_ENABLE

#include "usart.h"

int fputc(int ch, FILE *f)
{
    (void)f;
    HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, HAL_MAX_DELAY);
    return ch;
}

#else

int fputc(int ch, FILE *f)
{
    (void)f;
    return ch;
}

#endif
