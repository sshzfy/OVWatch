#ifndef __TASK_SENSOR_H__
#define __TASK_SENSOR_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#define TASK_SENSOR_AHT_READY              (1U << 0) // AHT 传感器就绪标志位
#define TASK_SENSOR_BAROMETER_READY        (1U << 1) // 气压传感器就绪标志位

    /* ================ 发布给显示任务的最新传感器快照 ================ */
    typedef struct
    {
        float temperature; // 温度，单位：℃
        float humidity;    // 相对湿度，单位：%RH
    } TaskSensor_Environment_t;

    typedef struct
    {
        float pressure_pa; // 补偿后的压力，单位 Pa
    } TaskSensor_Barometer_t;

    bool TaskSensor_Create(uint8_t ready_flags);
    bool TaskSensor_ConsumeEnvironment(TaskSensor_Environment_t *data);
    bool TaskSensor_ConsumeBarometer(TaskSensor_Barometer_t *data);

#ifdef __cplusplus
}
#endif

#endif /* __TASK_SENSOR_H__ */
