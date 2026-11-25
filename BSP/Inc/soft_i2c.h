/**
 ******************************************************************************
 * @file    soft_i2c.h
 * @brief   软件模拟 I2C（开漏输出 + 内部上拉）
 *
 *           - 引脚由 Soft_I2C_t 指定，SCL/SDA 可以接在不同端口；
 *           - 等 SCL 被释放时带超时，避免从机时钟拉伸把任务卡死；
 *           - 一次完整传输（起始 -> 停止）持有一把互斥锁，多任务可共用总线；
 *           - 提供 9 个时钟脉冲的总线恢复，处理从机拉死 SDA 的情况。
 *
 *          调度器未启动时 mutex 保持 NULL，此时不加锁；调度器启动后由
 *          Soft_I2C_Init() / Soft_I2C_MutexCreate() 补建。
 ******************************************************************************
 */
#ifndef __SOFT_I2C_H__
#define __SOFT_I2C_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include "main.h"
#include "delay.h"
#include "FreeRTOS.h"
#include "semphr.h"

#define SOFT_I2C_DELAY          2
#define SOFT_I2C_TIMEOUT        0xFFFFU // 超时时间

  /* Software I2C 结构体 */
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
  void Soft_I2C_MutexDelete(Soft_I2C_t *i2c);
  void Soft_I2C_BUSRecover(Soft_I2C_t *i2c);
  void Soft_I2C_Send_Byte(Soft_I2C_t *i2c, uint8_t data);
  uint8_t Soft_I2C_Receive_Byte(Soft_I2C_t *i2c, uint8_t ack_flag);
  uint8_t Soft_I2C_Send_Bytes(Soft_I2C_t *i2c, uint8_t dev_addr, uint8_t reg_addr, uint8_t *data, uint8_t len);
  uint8_t Soft_I2C_Receive_Bytes(Soft_I2C_t *i2c, uint8_t dev_addr, uint8_t reg_addr, uint8_t *data, uint8_t len);

#ifdef __cplusplus
}
#endif

#endif /* __SOFT_I2C_H__ */
