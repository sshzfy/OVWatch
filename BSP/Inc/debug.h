#ifndef __DEBUG_H__
#define __DEBUG_H__

#include <stdio.h>

/* 调试串口打印总开关：0=关闭(默认) 1=启用 */
#ifndef DEBUG_UART_ENABLE
#define DEBUG_UART_ENABLE 0
#endif

#if DEBUG_UART_ENABLE
#define DBG_PRINTF(...) printf(__VA_ARGS__)
#else
#define DBG_PRINTF(...) ((void)0)
#endif

#endif /* __DEBUG_H__ */
