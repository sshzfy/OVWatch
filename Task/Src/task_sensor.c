#include "task_sensor.h"
#include "config.h"
#include "aht21.h"
#include "mpu6050.h"

#include "FreeRTOS.h"
#include "task.h"

volatile AHT_Data_t aht_data;
volatile MPU_RawData_t mpu_data;

static void TaskSensor(void *pvParameters)
{
    (void)pvParameters;

    (void)AHT_Init();
    (void)MPU_DMP_Init();

    for (;;)
    {
        if (AHT_ReadData(&aht_data))
        {
            // 处理 AHT 数据
        }
        if (MPU_DMP_GetData(&mpu_data, NULL))
        {
            // 处理 MPU 数据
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
