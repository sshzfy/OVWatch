#include "task_sensor.h"
#include "config.h"
#include "app_status.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/* 每类传感器只保留最新一份数据，显示任务按需消费 */
static QueueHandle_t s_environment_queue = NULL; // AHT21 数据队列
static QueueHandle_t s_barometer_queue = NULL;   // 气压传感器数据队列
static uint8_t s_active_flags = 0U;              // 本任务负责的传感器

/** @brief 传感器周期任务：按就绪标志依次读取 AHT21 和 SPL06
 *  @note AHT21 一次测量需要 80~200 ms；5 分钟周期下让气压晚读一会儿没有影响，
 *        因此把两个同周期、同总线的传感器合并到一个任务，省一套栈和 TCB。
 */
static void TaskSensor(void *pvParameters)
{
    TickType_t last_wake_tick = xTaskGetTickCount();
    AHT_Data_t aht_data;
    SPL06_Data_t spl06_data;

    (void)pvParameters;

    for (;;)
    {
        if ((s_active_flags & TASK_SENSOR_AHT_READY) != 0U)
        {
            Sensor_Status_t read_result = AHT_ReadData(&aht_data);

            if (read_result == SENSOR_OK)
            {
                if (s_environment_queue != NULL)
                {
                    (void)xQueueOverwrite(s_environment_queue, &aht_data);
                }
            }
            else
            {
                AppStatus_Report((uint32_t)APP_STATUS_AHT_READ_BASE + (uint32_t)read_result);
            }
        }

        if ((s_active_flags & TASK_SENSOR_BAROMETER_READY) != 0U)
        {
            Sensor_Status_t read_result = SPL06_Read(&spl06_data);

            if (read_result == SENSOR_OK)
            {
                if (s_barometer_queue != NULL)
                {
                    (void)xQueueOverwrite(s_barometer_queue, &spl06_data);
                }
            }
            else
            {
                AppStatus_Report((uint32_t)APP_STATUS_BARO_READ_BASE + (uint32_t)read_result);
            }
        }

        vTaskDelayUntil(&last_wake_tick, pdMS_TO_TICKS(TASK_SENSOR_PERIOD_MS));
    }
}

/** @brief 按传感器就绪状态创建数据队列和合并后的周期任务 */
bool TaskSensor_Create(uint8_t ready_flags)
{
    bool aht_ready = (ready_flags & TASK_SENSOR_AHT_READY) != 0U;
    bool barometer_ready = (ready_flags & TASK_SENSOR_BAROMETER_READY) != 0U;
    uint8_t active_flags = 0U;

    if (s_active_flags != 0U)
    {
        return true; /* 已创建 */
    }

    if (aht_ready)
    {
        s_environment_queue = xQueueCreate(1U, sizeof(AHT_Data_t));
        if (s_environment_queue != NULL)
        {
            active_flags |= TASK_SENSOR_AHT_READY;
        }
        else
        {
            AppStatus_Report(APP_STATUS_AHT_QUEUE);
        }
    }

    if (barometer_ready)
    {
        s_barometer_queue = xQueueCreate(1U, sizeof(SPL06_Data_t));
        if (s_barometer_queue != NULL)
        {
            active_flags |= TASK_SENSOR_BAROMETER_READY;
        }
        else
        {
            AppStatus_Report(APP_STATUS_BARO_QUEUE);
        }
    }

    if (active_flags == 0U)
    {
        return false;
    }

    s_active_flags = active_flags;

    if (xTaskCreate(TaskSensor, TASK_SENSOR_NAME, TASK_SENSOR_STACK_WORDS, NULL,
                    TASK_SENSOR_PRIORITY, NULL) != pdPASS)
    {
        AppStatus_Report(APP_STATUS_SENSOR_TASK);
        if (s_environment_queue != NULL)
        {
            vQueueDelete(s_environment_queue);
            s_environment_queue = NULL;
        }
        if (s_barometer_queue != NULL)
        {
            vQueueDelete(s_barometer_queue);
            s_barometer_queue = NULL;
        }
        s_active_flags = 0U;
        return false;
    }

    return true;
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
bool TaskSensor_ConsumeBarometer(SPL06_Data_t *data)
{
    if ((data == NULL) || (s_barometer_queue == NULL))
    {
        return false;
    }

    return xQueueReceive(s_barometer_queue, data, 0U) == pdPASS;
}
