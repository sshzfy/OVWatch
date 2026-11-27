#ifndef __TASK_SENSOR_H__
#define __TASK_SENSOR_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>

#include "aht21.h"
#include "mpu6050.h"

#define TASK_SENSOR_AHT_READY        (1U << 0) // AHT 传感器就绪标志位
#define TASK_SENSOR_MPU_READY        (1U << 1) // MPU 传感器就绪标志位

    typedef struct
    {
        AHT_Data_t aht_data;
        MPU_RawData_t mpu_data;
    } TaskSensor_Data_t;

    extern TaskSensor_Data_t task_sensor_data;

    bool TaskSensor_Create(void);

#ifdef __cplusplus
}
#endif

#endif /* __TASK_SENSOR_H__ */
