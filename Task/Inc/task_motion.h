#ifndef __TASK_MOTION_H__
#define __TASK_MOTION_H__

#include <stdbool.h>
#include <stdint.h>

#include "mpu6050.h"

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 运动任务当前状态 ================
     * 本阶段只负责把 MPU6050 的最新原始数据搬运到单槽队列，
     * 抬腕/静止/计步等判定逻辑尚未实现，后续在 task_motion.c 内扩展。 */

    bool TaskMotion_Create(bool mpu_ready);
    bool TaskMotion_ConsumeRaw(MPU_RawData_t *data);

#ifdef __cplusplus
}
#endif

#endif /* __TASK_MOTION_H__ */
