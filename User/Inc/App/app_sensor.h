#ifndef __APP_SENSOR_H__
#define __APP_SENSOR_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>

    /* ================ 运行期快照 ================ */
    typedef struct
    {
        float temperature;      // 温度，单位：℃
        float humidity;         // 相对湿度，单位：%
        float pressure_pa;      // 补偿后的压力，单位：Pa
        bool environment_valid; // 温湿度是否已有有效采样
        bool barometer_valid;   // 气压是否已有有效采样
    } AppSensor_Snapshot_t;

    void AppSensor_Publish(const AppSensor_Snapshot_t *snapshot);
    void AppSensor_Get(AppSensor_Snapshot_t *out);

#ifdef __cplusplus
}
#endif

#endif /* __APP_SENSOR_H__ */
