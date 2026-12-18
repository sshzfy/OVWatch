#include "task_motion.h"

#include "config.h"
#include "app_info.h"
#include "mpu6050.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/* 运动传感器最新值队列：只保留最后一帧，显示任务按需消费 */
static QueueHandle_t s_motion_queue = NULL;

/* ================ 任务循环 ================ */

/** @brief MPU6050 周期任务
 *  @note 当前只做最新原始数据的发布，不做抬腕/静止/计步等运动判定。 */
static void TaskMotion(void *pvParameters)
{
    TickType_t last_wake_tick = xTaskGetTickCount();
    MPU_RawData_t motion_data;
    TaskMotion_RawData_t motion_snapshot;

    (void)pvParameters;

    for (;;)
    {
        if (MPU_DMP_GetData(&motion_data, NULL) == SENSOR_OK)
        {
            motion_snapshot.accel_x = motion_data.accel_x;
            motion_snapshot.accel_y = motion_data.accel_y;
            motion_snapshot.accel_z = motion_data.accel_z;
            motion_snapshot.gyro_x = motion_data.gyro_x;
            motion_snapshot.gyro_y = motion_data.gyro_y;
            motion_snapshot.gyro_z = motion_data.gyro_z;
            motion_snapshot.gyro_dps_x = motion_data.gyro_dps_x;
            motion_snapshot.gyro_dps_y = motion_data.gyro_dps_y;
            motion_snapshot.gyro_dps_z = motion_data.gyro_dps_z;
            (void)xQueueOverwrite(s_motion_queue, &motion_snapshot);
        }

        vTaskDelayUntil(&last_wake_tick, pdMS_TO_TICKS(TASK_MOTION_PERIOD_MS));
    }
}

/* ================ 对外接口 ================ */

/** @brief 创建运动任务及其最新值队列；MPU 未就绪时不创建
 *  @param mpu_ready MPU6050 是否初始化成功
 *  @return true 表示任务已创建或无需创建，false 表示资源不足
 */
bool TaskMotion_Create(bool mpu_ready)
{
    if (mpu_ready == false)
    {
        return true;
    }

    s_motion_queue = xQueueCreate(1U, sizeof(TaskMotion_RawData_t));
    if (s_motion_queue == NULL)
    {
        AppStatus_Report(APP_STATUS_MOTION_QUEUE);
        return false;
    }

    if (xTaskCreate(TaskMotion, TASK_MOTION_NAME, TASK_MOTION_STACK_WORDS, NULL,
                    TASK_MOTION_PRIORITY, NULL) != pdPASS)
    {
        vQueueDelete(s_motion_queue);
        s_motion_queue = NULL;
        AppStatus_Report(APP_STATUS_MOTION_TASK);
        return false;
    }

    return true;
}

/** @brief 非阻塞消费最新 MPU6050 原始数据 */
bool TaskMotion_ConsumeRaw(TaskMotion_RawData_t *data)
{
    if (s_motion_queue == NULL)
    {
        return false;
    }

    return xQueueReceive(s_motion_queue, data, 0U) == pdPASS;
}
