#include "task_init.h"
#include "config.h"
#include "aht21.h"
#include "delay.h"
#include "lcd.h"
#include "mpu6050.h"
#include "touch.h"

#include "FreeRTOS.h"
#include "task.h"

static void TaskInit(void *pvParameters)
{
    (void)pvParameters;

    /* 初始化所有硬件 */
    while (1)
    {
        DWT_Init();
    }
}

bool TaskInit_Init(void)
{
    if (xTaskCreate(TaskInit, TASK_INIT_NAME, TASK_INIT_STACK_WORDS, NULL, TASK_INIT_PRIORITY, NULL) != pdPASS)
    {
        return false;
    }
    vTaskDelete(NULL);

    return true;
}
