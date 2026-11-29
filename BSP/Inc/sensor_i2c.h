#ifndef __SENSOR_I2C_H__
#define __SENSOR_I2C_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>

#include "sensor_status.h"
#include "soft_i2c.h"

    Sensor_Status_t SensorI2C_Init(void);
    Soft_I2C_t *SensorI2C_Get(void);

#ifdef __cplusplus
}
#endif

#endif /* __SENSOR_I2C_H__ */
