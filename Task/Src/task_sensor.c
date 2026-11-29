#include "task_sensor.h"
#include "config.h"
#include "ui_debug.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

typedef struct
{
    AHT_Data_t aht_data;
    Barometer_Data_t barometer_data;
    MPU_RawData_t mpu_data;
} SensorData_t;

static SensorData_t s_sensor_data;

/* 每类传感器只保留最新一份数据，显示任务按需消费 */
static QueueHandle_t s_environment_queue = NULL; // 环境传感器数据队列
static QueueHandle_t s_barometer_queue = NULL;   // 气压传感器数据队列
static QueueHandle_t s_motion_queue = NULL;      // 运动传感器数据队列

/** @brief AHT21 周期任务：按环境采样周期读取温湿度并发布最新值 */
static void TaskEnvironment(void *pvParameters)
{
    TickType_t last_wake_tick = xTaskGetTickCount();

    (void)pvParameters;
    UiDebug_ReportError(20U);

    for (;;)
    {
        Sensor_Status_t read_result;

        UiDebug_ReportError(21U);
        read_result = AHT_ReadData(&s_sensor_data.aht_data);
        if (read_result == SENSOR_OK)
        {
            UiDebug_ReportError(22U);
            if ((s_environment_queue != NULL) &&
                (xQueueOverwrite(s_environment_queue, &s_sensor_data.aht_data) == pdPASS))
            {
                UiDebug_ReportError(23U);
            }
        }
        else
        {
            UiDebug_ReportError(30U + (uint32_t)read_result);
        }

        vTaskDelayUntil(&last_wake_tick, pdMS_TO_TICKS(TASK_ENV_PERIOD_MS));
    }
}

/** @brief MPU6050 周期任务：按运动采样周期读取 FIFO 并发布最新值 */
static void TaskMotion(void *pvParameters)
{
    TickType_t last_wake_tick = xTaskGetTickCount();

    (void)pvParameters;

    for (;;)
    {
        if ((s_motion_queue != NULL) && (MPU_DMP_GetData(&s_sensor_data.mpu_data, NULL) == SENSOR_OK))
        {
            (void)xQueueOverwrite(s_motion_queue, &s_sensor_data.mpu_data);
        }

        vTaskDelayUntil(&last_wake_tick, pdMS_TO_TICKS(TASK_MOTION_PERIOD_MS));
    }
}

/** @brief 按传感器就绪状态创建独立周期任务及各自的最新值队列 */
bool TaskSensor_Create(uint8_t ready_flags)
{
    TaskHandle_t environment_task = NULL;
    TaskHandle_t motion_task = NULL;
    bool aht_ready = ready_flags & TASK_SENSOR_AHT_READY;
    bool mpu_ready = ready_flags & TASK_SENSOR_MPU_READY;
    bool ret = false;

    if (aht_ready)
    {
        s_environment_queue = xQueueCreate(1U, sizeof(AHT_Data_t));
        if (s_environment_queue != NULL)
        {
            if (xTaskCreate(TaskEnvironment, TASK_ENV_NAME, TASK_ENV_STACK_WORDS, NULL, TASK_ENV_PRIORITY, &environment_task) == pdPASS)
            {
                UiDebug_ReportError(11U);
                ret = true;
            }
            else
            {
                UiDebug_ReportError(3U);
                vQueueDelete(s_environment_queue);
                s_environment_queue = NULL;
            }
        }
        else
        {
            UiDebug_ReportError(2U);
        }
    }

    if (mpu_ready)
    {
        s_motion_queue = xQueueCreate(1U, sizeof(MPU_RawData_t));
        if (s_motion_queue != NULL)
        {
            if (xTaskCreate(TaskMotion, TASK_MOTION_NAME, TASK_MOTION_STACK_WORDS, NULL, TASK_MOTION_PRIORITY, &motion_task) == pdPASS)
            {
                ret = true;
            }
            else
            {
                vQueueDelete(s_motion_queue);
                s_motion_queue = NULL;
            }
        }
    }

    return ret;
}

/** @brief 非阻塞消费最新 AHT21 数据 */
bool TaskSensor_ConsumeEnvironment(AHT_Data_t *data)
{
    if ((data == NULL) || (s_environment_queue == NULL))
    {
        return false;
    }

    return xQueueReceive(s_environment_queue, data, pdMS_TO_TICKS(1U)) == pdPASS;
}

/** @brief 非阻塞消费最新 MPU6050 数据 */
bool TaskSensor_ConsumeMotion(MPU_RawData_t *data)
{
    if ((data == NULL) || (s_motion_queue == NULL))
    {
        return false;
    }

    return xQueueReceive(s_motion_queue, data, pdMS_TO_TICKS(1U)) == pdPASS;
}
