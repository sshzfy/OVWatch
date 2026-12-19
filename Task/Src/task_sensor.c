#include "task_sensor.h"
#include "config.h"
#include "app_info.h"
#include "app_sensor.h"

#include "aht21.h"
#include "barometer.h"

#include "FreeRTOS.h"
#include "task.h"

static uint8_t s_active_flags = 0U; // 本任务负责的传感器

/* ================ 任务循环 ================ */

/** @brief 传感器周期任务：按就绪标志依次读取 AHT21 和 SPL06，并发布合并快照 */
static void TaskSensor(void *pvParameters)
{
    TickType_t last_wake_tick = xTaskGetTickCount();
    AHT_Data_t aht_data;
    SPL06_Data_t spl06_data;
    AppSensor_Snapshot_t snapshot = {0};

    (void)pvParameters;

    for (;;)
    {
        if ((s_active_flags & TASK_SENSOR_AHT_READY) != 0U)
        {
            Sensor_Status_t read_result = AHT_ReadData(&aht_data);

            if (read_result == SENSOR_OK)
            {
                snapshot.temperature = aht_data.temperature;
                snapshot.humidity = aht_data.humidity;
                snapshot.environment_valid = true;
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
                snapshot.pressure_pa = spl06_data.pressure_comp;
                snapshot.barometer_valid = true;
            }
            else
            {
                AppStatus_Report((uint32_t)APP_STATUS_BARO_READ_BASE + (uint32_t)read_result);
            }
        }

        AppSensor_Publish(&snapshot);
        vTaskDelayUntil(&last_wake_tick, pdMS_TO_TICKS(TASK_SENSOR_PERIOD_MS));
    }
}

/* ================ 对外接口 ================ */

/** @brief 按传感器就绪状态创建合并后的周期任务 */
bool TaskSensor_Create(uint8_t ready_flags)
{
    uint8_t active_flags = (uint8_t)(ready_flags & (TASK_SENSOR_AHT_READY | TASK_SENSOR_BAROMETER_READY));

    if (active_flags == 0U)
    {
        return false;
    }

    s_active_flags = active_flags;

    if (xTaskCreate(TaskSensor, TASK_SENSOR_NAME, TASK_SENSOR_STACK_WORDS, NULL, TASK_SENSOR_PRIORITY, NULL) != pdPASS)
    {
        s_active_flags = 0U;
        AppStatus_Report(APP_STATUS_SENSOR_TASK);
        return false;
    }

    return true;
}
