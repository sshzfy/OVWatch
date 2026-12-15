#ifndef __LV_PORT_TICK_H__
#define __LV_PORT_TICK_H__

/* LVGL tick 源：直接共用 FreeRTOS SysTick。
 * FreeRTOSConfig.h 中 configTICK_RATE_HZ = 1000，因此 1 tick = 1 ms。 */
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#define LV_PORT_TICK_MS() ((uint32_t)xTaskGetTickCount())

#endif /* __LV_PORT_TICK_H__ */
