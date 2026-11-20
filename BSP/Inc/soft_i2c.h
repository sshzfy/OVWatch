#ifndef __SOFT_I2C_H__
#define __SOFT_I2C_H__

#include <stdint.h>

#include "main.h"

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 软件 I2C 结构体 ================ */
    typedef struct
    {
        GPIO_TypeDef *SCL_Port;
        GPIO_TypeDef *SDA_Port;
        uint16_t SCL_Pin;
        uint16_t SDA_Pin;
    } Soft_I2C_t;

    static inline void Soft_I2C_SDA_HIGH(Soft_I2C_t *Soft_I2C)
    {
        HAL_GPIO_WritePin(Soft_I2C->SDA_Port, Soft_I2C->SDA_Pin, GPIO_PIN_SET);
    }

    static inline void Soft_I2C_SDA_LOW(Soft_I2C_t *Soft_I2C)
    {
        HAL_GPIO_WritePin(Soft_I2C->SDA_Port, Soft_I2C->SDA_Pin, GPIO_PIN_RESET);
    }

    static inline void Soft_I2C_SCL_HIGH(Soft_I2C_t *Soft_I2C)
    {
        HAL_GPIO_WritePin(Soft_I2C->SCL_Port, Soft_I2C->SCL_Pin, GPIO_PIN_SET);
    }

    static inline void Soft_I2C_SCL_LOW(Soft_I2C_t *Soft_I2C)
    {
        HAL_GPIO_WritePin(Soft_I2C->SCL_Port, Soft_I2C->SCL_Pin, GPIO_PIN_RESET);
    }

    static inline uint8_t Soft_I2C_Read_SDA(Soft_I2C_t *Soft_I2C)
    {
        return (HAL_GPIO_ReadPin(Soft_I2C->SDA_Port, Soft_I2C->SDA_Pin) == GPIO_PIN_SET) ? 1U : 0U;
    }

    void Soft_I2C_Init(Soft_I2C_t *Soft_I2C);
    void Soft_I2C_Send_Byte(Soft_I2C_t *Soft_I2C, uint8_t data);
    uint8_t Soft_I2c_Receive_Byte(Soft_I2C_t *Soft_I2C, uint8_t ack_flag);
    uint8_t Soft_I2C_Send_Bytes(Soft_I2C_t *Soft_I2C, uint8_t dev_addr, uint8_t reg_addr, uint8_t *data, uint8_t len);
    uint8_t Soft_I2C_Receive_Bytes(Soft_I2C_t *Soft_I2C, uint8_t dev_addr, uint8_t reg_addr, uint8_t *data, uint8_t len);

#ifdef __cplusplus
}
#endif

#endif /* __SOFT_I2C_H__ */
