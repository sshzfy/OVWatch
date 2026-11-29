#include "task_sensor.h"
#include "config.h"
#include "ui_debug.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/* 每类传感器只保留最新一份数据，显示任务按需消费 */
static QueueHandle_t s_environment_queue = NULL; // AHT21 数据队列
static QueueHandle_t s_barometer_queue = NULL;   // 气压传感器数据队列
static QueueHandle_t s_motion_queue = NULL;      // 运动传感器数据队列

/** @brief AHT21 周期任务 */
static void TaskEnvironment(void *pvParameters)
{
    TickType_t last_wake_tick = xTaskGetTickCount();
    AHT_Data_t aht_data;

    (void)pvParameters;
    UiDebug_ReportError(20U);

    for (;;)
    {
        Sensor_Status_t read_result;

        UiDebug_ReportError(21U);
        read_result = AHT_ReadData(&aht_data);
        if (read_result == SENSOR_OK)
        {
            UiDebug_ReportError(22U);
            if ((s_environment_queue != NULL) &&
                (xQueueOverwrite(s_environment_queue, &aht_data) == pdPASS))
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

/** @brief 气压计周期任务 */
static void TaskBarometer(void *pvParameters)
{
    TickType_t last_wake_tick = xTaskGetTickCount();
    Barometer_Data_t barometer_data;

    (void)pvParameters;
    UiDebug_ReportError(14U); /* 气压任务启动 */

    for (;;)
    {
        Sensor_Status_t read_result = Barometer_Read(&barometer_data);

        if (read_result == SENSOR_OK)
        {
            if ((s_barometer_queue != NULL) &&
                (xQueueOverwrite(s_barometer_queue, &barometer_data) == pdPASS))
            {
                UiDebug_ReportError(15U); /* 气压数据已发布 */
            }
        }
        else if (read_result != SENSOR_ERR_NOT_READY)
        {
            UiDebug_ReportError(70U + (uint32_t)read_result);
        }

        vTaskDelayUntil(&last_wake_tick, pdMS_TO_TICKS(TASK_BAROMETER_PERIOD_MS));
    }
}

/** @brief MPU6050 周期任务 */
static void TaskMotion(void *pvParameters)
{
    TickType_t last_wake_tick = xTaskGetTickCount();
    MPU_RawData_t motion_data;

    (void)pvParameters;

    for (;;)
    {
        if ((s_motion_queue != NULL) && (MPU_DMP_GetData(&motion_data, NULL) == SENSOR_OK))
        {
            (void)xQueueOverwrite(s_motion_queue, &motion_data);
        }

        vTaskDelayUntil(&last_wake_tick, pdMS_TO_TICKS(TASK_MOTION_PERIOD_MS));
    }
}

/** @brief 按传感器就绪状态创建独立周期任务及各自的最新值队列 */
bool TaskSensor_Create(uint8_t ready_flags)
{
    TaskHandle_t environment_task = NULL;
    TaskHandle_t barometer_task = NULL;
    TaskHandle_t motion_task = NULL;
    bool aht_ready = (ready_flags & TASK_SENSOR_AHT_READY) != 0U;
    bool barometer_ready = (ready_flags & TASK_SENSOR_BAROMETER_READY) != 0U;
    bool mpu_ready = (ready_flags & TASK_SENSOR_MPU_READY) != 0U;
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

    if (barometer_ready)
    {
        s_barometer_queue = xQueueCreate(1U, sizeof(Barometer_Data_t));
        if (s_barometer_queue != NULL)
        {
            if (xTaskCreate(TaskBarometer, TASK_BAROMETER_NAME, TASK_BAROMETER_STACK_WORDS, NULL, TASK_BAROMETER_PRIORITY, &barometer_task) == pdPASS)
            {
                UiDebug_ReportError(12U);
                ret = true;
            }
            else
            {
                UiDebug_ReportError(5U);
                vQueueDelete(s_barometer_queue);
                s_barometer_queue = NULL;
            }
        }
        else
        {
            UiDebug_ReportError(4U);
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

    return xQueueReceive(s_environment_queue, data, 0U) == pdPASS;
}

/** @brief 非阻塞消费最新气压数据 */
bool TaskSensor_ConsumeBarometer(Barometer_Data_t *data)
{
    if ((data == NULL) || (s_barometer_queue == NULL))
    {
        return false;
    }

    return xQueueReceive(s_barometer_queue, data, 0U) == pdPASS;
}

/** @brief 非阻塞消费最新 MPU6050 数据 */
bool TaskSensor_ConsumeMotion(MPU_RawData_t *data)
{
    if ((data == NULL) || (s_motion_queue == NULL))
    {
        return false;
    }

    return xQueueReceive(s_motion_queue, data, 0U) == pdPASS;
}
