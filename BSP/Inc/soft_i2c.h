#ifndef __SOFT_I2C_H__
#define __SOFT_I2C_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include "stm32f4xx_hal.h"
#include "sensor_status.h"
#include "FreeRTOS.h"
#include "semphr.h"

#define SOFT_I2C_DELAY 2
#define SOFT_I2C_TIMEOUT 0xFFFFU      // 超时时间
#define SOFT_I2C_LOCK_TIMEOUT_MS 500U // 总线锁等待上限

  /* ================ Software I2C 结构体 ================ */
  typedef struct
  {
    GPIO_TypeDef *scl_gpio;
    GPIO_TypeDef *sda_gpio;
    uint16_t scl_pin;
    uint16_t sda_pin;
    SemaphoreHandle_t mutex; // 互斥锁句柄，用于保护 I2C 操作
  } Soft_I2C_t;

  void Soft_I2C_Init(Soft_I2C_t *i2c);
  void Soft_I2C_MutexCreate(Soft_I2C_t *i2c);
  void Soft_I2C_BUSRecover(Soft_I2C_t *i2c);
  Sensor_Status_t Soft_I2C_SendBytes(Soft_I2C_t *i2c, uint8_t dev_addr, uint8_t reg_addr, uint8_t *data, uint8_t len);
  Sensor_Status_t Soft_I2C_ReceiveBytes(Soft_I2C_t *i2c, uint8_t dev_addr, uint8_t reg_addr, uint8_t *data, uint8_t len);
  Sensor_Status_t Soft_I2C_ReceiveBytesDirect(Soft_I2C_t *i2c, uint8_t dev_addr, uint8_t *data, uint8_t len);

#ifdef __cplusplus
}
#endif

#endif /* __SOFT_I2C_H__ */
