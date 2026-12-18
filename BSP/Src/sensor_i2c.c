#include "main.h"
#include "sensor_i2c.h"

static Soft_I2C_t s_sensor_i2c =
    {
        .scl_gpio = SENSOR_SCL_GPIO_Port,
        .sda_gpio = SENSOR_SDA_GPIO_Port,
        .scl_pin = SENSOR_SCL_Pin,
        .sda_pin = SENSOR_SDA_Pin,
        .mutex = NULL,
};

static bool s_initialized = false;

/* ================ 共享 I2C 总线 ================ */

/** @brief 初始化传感器公共总线及总线事务锁 */
Sensor_Status_t SensorI2C_Init(void)
{
    if (s_initialized == true)
    {
        return SENSOR_OK;
    }

    Soft_I2C_Init(&s_sensor_i2c);
    Soft_I2C_MutexCreate(&s_sensor_i2c);

    if (s_sensor_i2c.mutex == NULL)
    {
        return SENSOR_ERR_MUTEX;
    }

    s_initialized = true;
    
    return SENSOR_OK;
}

/** @brief 获取传感器公共总线实例 */
Soft_I2C_t *SensorI2C_Get(void)
{
    return &s_sensor_i2c;
}
