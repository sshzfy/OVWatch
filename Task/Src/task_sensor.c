#include "task_sensor.h"
#include "config.h"

#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

TaskSensor_Data_t task_sensor_data;

static void TaskSensor(void *pvParameters)
{
    uint8_t ready_flags = 0U;
    (void)pvParameters;

    for (;;)
    {
        if ((ready_flags & TASK_SENSOR_AHT_READY) != 0U)
        {
            (void)AHT_ReadData(&task_sensor_data.aht_data);
        }
        if ((ready_flags & TASK_SENSOR_MPU_READY) != 0U)
        {
            (void)MPU_DMP_GetData(&task_sensor_data.mpu_data, NULL);
        }

        /* AHT 读取自身会阻塞等待测量完成；只有 MPU 可用时显式让出 CPU，避免忙等。 */
        if ((ready_flags & TASK_SENSOR_AHT_READY) == 0U)
        {
            vTaskDelay(pdMS_TO_TICKS(TASK_SENSOR_PERIOD_MS));
        }
    }
}

bool TaskSensor_Create(void)
{
    if (xTaskCreate(TaskSensor, TASK_SENSOR_NAME, TASK_SENSOR_STACK_WORDS, NULL, TASK_SENSOR_PRIORITY, NULL) != pdPASS)
    {
        return false;
    }

    return true;
}
