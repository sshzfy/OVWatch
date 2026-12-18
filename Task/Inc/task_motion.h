#ifndef __TASK_MOTION_H__
#define __TASK_MOTION_H__

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 运动任务当前状态 ================
     * 本阶段只负责把 MPU6050 的最新原始数据搬运到单槽队列，
     * 抬腕/静止/计步等判定逻辑尚未实现，后续在 task_motion.c 内扩展。 */

    typedef struct
    {
        int16_t accel_x; // 加速度原始 LSB，量程 ±4G
        int16_t accel_y;
        int16_t accel_z;
        int16_t gyro_x; // 陀螺仪原始 LSB，量程 ±2000dps
        int16_t gyro_y;
        int16_t gyro_z;
        float gyro_dps_x; // 陀螺仪数据，单位：°/s
        float gyro_dps_y;
        float gyro_dps_z;
    } TaskMotion_RawData_t;

    bool TaskMotion_Create(bool mpu_ready);
    bool TaskMotion_ConsumeRaw(TaskMotion_RawData_t *data);

#ifdef __cplusplus
}
#endif

#endif /* __TASK_MOTION_H__ */
