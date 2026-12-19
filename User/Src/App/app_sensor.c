#include "app_sensor.h"

#include "FreeRTOS.h"
#include "task.h"

/* ================ 快照状态 ================ */

static AppSensor_Snapshot_t s_snapshot = {0};

/* ================ 快照发布与读取 ================ */

/** @brief 发布一份最新传感器快照，供显示任务读取
 *  @param snapshot 待发布快照，必须为有效指针
 */
void AppSensor_Publish(const AppSensor_Snapshot_t *snapshot)
{
    taskENTER_CRITICAL();
    s_snapshot = *snapshot;
    taskEXIT_CRITICAL();
}

/** @brief 读取最近一次发布的传感器快照
 *  @param out 输出快照，必须为有效指针
 */
void AppSensor_Get(AppSensor_Snapshot_t *out)
{
    taskENTER_CRITICAL();
    *out = s_snapshot;
    taskEXIT_CRITICAL();
}
