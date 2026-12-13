#include "FreeRTOS.h"
#include "task.h"

#include "main.h"

/* heap_4.c 配置为使用应用提供的堆 */
uint8_t ucHeap[configTOTAL_HEAP_SIZE];

#if (configSUPPORT_STATIC_ALLOCATION == 1)
/* FreeRTOS 创建静态分配的空闲任务 */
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
#endif

/* configASSERT 失败位置；调试器查看 g_assert_file / g_assert_line */
volatile const char *g_assert_file = NULL;
volatile uint32_t g_assert_line = 0U;

void vAssertCalled(const char *file, int line)
{
  portDISABLE_INTERRUPTS();

  g_assert_file = file;
  g_assert_line = (uint32_t)line;

  for (;;)
  {
  }
}

#if (configCHECK_FOR_STACK_OVERFLOW > 0)

volatile const char *g_stack_overflow_task = NULL;

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
  (void)xTask;

  g_stack_overflow_task = pcTaskName;

  Error_Handler();
}
#endif
