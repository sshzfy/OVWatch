#ifndef __TASK_SENSOR_H__
#define __TASK_SENSOR_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#include "aht21.h"
#include "mpu6050.h"
#include "barometer.h"

#define TASK_SENSOR_AHT_READY              (1U << 0) // AHT 传感器就绪标志位
#define TASK_SENSOR_BAROMETER_READY        (1U << 1) // 气压传感器就绪标志位
#define TASK_SENSOR_MPU_READY              (1U << 2) // MPU 传感器就绪标志位

    bool TaskSensor_Create(uint8_t ready_flags);
    bool TaskSensor_ConsumeEnvironment(AHT_Data_t *data);
    bool TaskSensor_ConsumeMotion(MPU_RawData_t *data);
    bool TaskSensor_ConsumeBarometer(Barometer_Data_t *data);

#ifdef __cplusplus
}
#endif

#endif /* __TASK_SENSOR_H__ */
