/**
  ******************************************************************************
  * @file    freertos.c
  * @brief   FreeRTOS application hooks and memory definitions.
  ******************************************************************************
  */

#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"

/* heap_4.c is configured to use an application-provided heap. */
uint8_t ucHeap[configTOTAL_HEAP_SIZE];

/* FreeRTOS creates the idle task with static allocation. */
static StaticTask_t xIdleTaskTCB;
static StackType_t xIdleTaskStack[configMINIMAL_STACK_SIZE];

void vApplicationGetIdleTaskMemory(StaticTask_t **ppxIdleTaskTCBBuffer,
                                   StackType_t **ppxIdleTaskStackBuffer,
                                   uint32_t *pulIdleTaskStackSize)
{
  *ppxIdleTaskTCBBuffer = &xIdleTaskTCB;
  *ppxIdleTaskStackBuffer = xIdleTaskStack;
  *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}

#if (configUSE_TIMERS == 1)
/*软件定时器 */
static StaticTask_t xTimerTaskTCB;
static StackType_t xTimerTaskStack[configTIMER_TASK_STACK_DEPTH];

void vApplicationGetTimerTaskMemory(StaticTask_t **ppxTimerTaskTCBBuffer,
                                    StackType_t **ppxTimerTaskStackBuffer,
                                    uint32_t *pulTimerTaskStackSize)
{
  *ppxTimerTaskTCBBuffer = &xTimerTaskTCB;
  *ppxTimerTaskStackBuffer = xTimerTaskStack;
  *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
}
#endif

void vAssertCalled(const char *file, int line)
{
  (void)file;
  (void)line;

  portDISABLE_INTERRUPTS();
  for (;;)
  {
  }
}
