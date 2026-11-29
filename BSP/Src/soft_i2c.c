#include "soft_i2c.h"
#include "delay.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

/* 总线锁只保护单次 Start/Stop 事务；设备状态锁由上层驱动持有。 */
static uint8_t Soft_I2C_Lock(Soft_I2C_t *i2c)
{
    if ((i2c == NULL) || (i2c->mutex == NULL))
    {
        return 0U;
    }

    return (xSemaphoreTake(i2c->mutex, portMAX_DELAY) == pdTRUE) ? 1U : 0U;
}

static void Soft_I2C_Unlock(Soft_I2C_t *i2c)
{
    if ((i2c != NULL) && (i2c->mutex != NULL))
    {
        (void)xSemaphoreGive(i2c->mutex);
    }
}

/* ================ 基础引脚操作 ================ */
static inline void Soft_I2C_SCL_H(Soft_I2C_t *i2c) { HAL_GPIO_WritePin(i2c->scl_gpio, i2c->scl_pin, GPIO_PIN_SET); }
static inline void Soft_I2C_SCL_L(Soft_I2C_t *i2c) { HAL_GPIO_WritePin(i2c->scl_gpio, i2c->scl_pin, GPIO_PIN_RESET); }
static inline void Soft_I2C_SDA_H(Soft_I2C_t *i2c) { HAL_GPIO_WritePin(i2c->sda_gpio, i2c->sda_pin, GPIO_PIN_SET); }
static inline void Soft_I2C_SDA_L(Soft_I2C_t *i2c) { HAL_GPIO_WritePin(i2c->sda_gpio, i2c->sda_pin, GPIO_PIN_RESET); }
static inline uint8_t Soft_I2C_SCL_Read(Soft_I2C_t *i2c) { return HAL_GPIO_ReadPin(i2c->scl_gpio, i2c->scl_pin); }
static inline uint8_t Soft_I2C_SDA_Read(Soft_I2C_t *i2c) { return HAL_GPIO_ReadPin(i2c->sda_gpio, i2c->sda_pin); }

/* ================ 前向声明 ================ */
static void Soft_I2C_Start(Soft_I2C_t *i2c);
static void Soft_I2C_Stop(Soft_I2C_t *i2c);
static uint8_t Soft_I2C_Wait_Ack(Soft_I2C_t *i2c);
static void Soft_I2C_Send_ACK(Soft_I2C_t *i2c);
static void Soft_I2C_Send_NACK(Soft_I2C_t *i2c);
static void Soft_I2C_SendByte(Soft_I2C_t *i2c, uint8_t data);
static uint8_t Soft_I2C_ReceiveByte(Soft_I2C_t *i2c, uint8_t ack_flag);

/* ================ 内部工具函数 ================ */

/** @brief  使能 GPIO 端口时钟(根据端口自动判断)
 *  @param gpio GPIO 端口指针
 * */
static void Soft_I2C_GPIO_ClkEnable(GPIO_TypeDef *gpio)
{
    if (gpio == GPIOA)
    {
        __HAL_RCC_GPIOA_CLK_ENABLE();
    }
#ifdef GPIOB
    else if (gpio == GPIOB)
    {
        __HAL_RCC_GPIOB_CLK_ENABLE();
    }
#endif
#ifdef GPIOC
    else if (gpio == GPIOC)
    {
        __HAL_RCC_GPIOC_CLK_ENABLE();
    }
#endif
#ifdef GPIOD
    else if (gpio == GPIOD)
    {
        __HAL_RCC_GPIOD_CLK_ENABLE();
    }
#endif
#ifdef GPIOE
    else if (gpio == GPIOE)
    {
        __HAL_RCC_GPIOE_CLK_ENABLE();
    }
#endif
}

/** @brief  等待 SCL 引脚高电平
 *  @param i2c I2C 结构体指针
 *  @return uint8_t 0: 成功 1: 超时
 */
static uint8_t Soft_I2C_SCL_H_Wait(Soft_I2C_t *i2c)
{
    uint32_t timeout = SOFT_I2C_TIMEOUT;
    Soft_I2C_SCL_H(i2c);
    while (!Soft_I2C_SCL_Read(i2c))
    {
        if (--timeout == 0U)
            return 1U;
    }
    return 0U;
}

static void Soft_I2C_Start(Soft_I2C_t *i2c)
{
    Soft_I2C_SDA_H(i2c);
    Soft_I2C_SCL_H(i2c);
    delay_us(SOFT_I2C_DELAY);

    Soft_I2C_SDA_L(i2c);
    delay_us(SOFT_I2C_DELAY);

    Soft_I2C_SCL_L(i2c);
    delay_us(SOFT_I2C_DELAY);
}

static void Soft_I2C_Stop(Soft_I2C_t *i2c)
{
    Soft_I2C_SDA_L(i2c);
    delay_us(SOFT_I2C_DELAY);

    Soft_I2C_SCL_H(i2c);
    delay_us(SOFT_I2C_DELAY);

    Soft_I2C_SDA_H(i2c);
    delay_us(SOFT_I2C_DELAY);
}

/* ================ I2C Ack/Nack ================ */
static uint8_t Soft_I2C_Wait_Ack(Soft_I2C_t *i2c)
{
    uint8_t ack = 0;

    /* 主机释放 SDA,交给从机驱动 */
    Soft_I2C_SDA_H(i2c);
    delay_us(SOFT_I2C_DELAY);

    /* 拉高 SCL,并等从机释放(时钟拉伸) */
    if (Soft_I2C_SCL_H_Wait(i2c))
        return 1U;
    delay_us(SOFT_I2C_DELAY);

    ack = Soft_I2C_SDA_Read(i2c);

    Soft_I2C_SCL_L(i2c);
    delay_us(SOFT_I2C_DELAY);

    return ack;
}

static void Soft_I2C_Send_ACK(Soft_I2C_t *i2c)
{
    Soft_I2C_SDA_L(i2c);
    delay_us(SOFT_I2C_DELAY);

    Soft_I2C_SCL_H(i2c);
    delay_us(SOFT_I2C_DELAY);

    Soft_I2C_SCL_L(i2c);
    delay_us(SOFT_I2C_DELAY);

    /* 释放SDA */
    Soft_I2C_SDA_H(i2c);
}

static void Soft_I2C_Send_NACK(Soft_I2C_t *i2c)
{
    Soft_I2C_SDA_H(i2c);
    delay_us(SOFT_I2C_DELAY);

    Soft_I2C_SCL_H(i2c);
    delay_us(SOFT_I2C_DELAY);

    Soft_I2C_SCL_L(i2c);
    delay_us(SOFT_I2C_DELAY);
}

/* ================ public API ================ */

void Soft_I2C_Init(Soft_I2C_t *i2c)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    if (i2c == NULL)
    {
        return;
    }

    /* 使能 GPIO 时钟(SCL/SDA 可能不是同一个端口) */
    Soft_I2C_GPIO_ClkEnable(i2c->scl_gpio);
    if (i2c->sda_gpio != i2c->scl_gpio)
        Soft_I2C_GPIO_ClkEnable(i2c->sda_gpio);

    /* 配置为开漏输出 + 内部上拉 */
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_OD;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Pin = i2c->scl_pin;
    HAL_GPIO_Init(i2c->scl_gpio, &GPIO_InitStruct);
    GPIO_InitStruct.Pin = i2c->sda_pin;
    HAL_GPIO_Init(i2c->sda_gpio, &GPIO_InitStruct);

    /* 初始化 I2C 引脚为高电平，总线释放状态 */
    Soft_I2C_SCL_H(i2c);
    Soft_I2C_SDA_H(i2c);
    delay_us(SOFT_I2C_DELAY);

    /* 互斥锁：调度器未启动:保持 NULL,由 Soft_I2C_MutexCreate() 补建 */
    if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING)
    {
        if (i2c->mutex == NULL)
            i2c->mutex = xSemaphoreCreateMutex();
    }
}

/** @brief  创建总线互斥锁 */
void Soft_I2C_MutexCreate(Soft_I2C_t *i2c)
{
    if (i2c == NULL || xTaskGetSchedulerState() != taskSCHEDULER_RUNNING)
        return;

    if (i2c->mutex == NULL)
        i2c->mutex = xSemaphoreCreateMutex();
}

/** @brief  删除总线互斥锁 */
void Soft_I2C_MutexDelete(Soft_I2C_t *i2c)
{
    if (i2c == NULL)
        return;
    if (i2c->mutex != NULL)
    {
        vSemaphoreDelete(i2c->mutex);
        i2c->mutex = NULL;
    }
}

/** @brief  总线恢复 */
void Soft_I2C_BUSRecover(Soft_I2C_t *i2c)
{
    if (Soft_I2C_Lock(i2c) == 0U)
    {
        return;
    }

    Soft_I2C_SDA_H(i2c);
    Soft_I2C_SCL_H(i2c);
    delay_us(SOFT_I2C_DELAY);

    /* 若 SDA 与 SCL 均已被释放,总线正常,无需恢复 */
    if (Soft_I2C_SDA_Read(i2c) && Soft_I2C_SCL_Read(i2c))
        goto out;

    /* 从机拉住了总线,发送最多 9 个时钟脉冲让它释放 SDA */
    for (uint8_t i = 0; i < 9U; i++)
    {
        Soft_I2C_SCL_L(i2c);
        delay_us(SOFT_I2C_DELAY);
        Soft_I2C_SCL_H(i2c);
        delay_us(SOFT_I2C_DELAY);
        if (Soft_I2C_SDA_Read(i2c))
            break;
    }

    Soft_I2C_Stop(i2c);

out:
    Soft_I2C_Unlock(i2c);
}

/**
 * @brief 发送一个字节
 * @param Soft_I2C I2C结构体指针
 * @param data 要发送的字节
 * */
static void Soft_I2C_SendByte(Soft_I2C_t *i2c, uint8_t data)
{
    for (uint8_t i = 0; i < 8; i++)
    {
        if (data & 0x80)
            Soft_I2C_SDA_H(i2c);
        else
            Soft_I2C_SDA_L(i2c);

        data <<= 1;

        /* 数据建立时间 */
        delay_us(SOFT_I2C_DELAY);

        /* 等待 SCL 引脚高电平 */
        (void)Soft_I2C_SCL_H_Wait(i2c);
        delay_us(SOFT_I2C_DELAY);

        Soft_I2C_SCL_L(i2c);
        delay_us(SOFT_I2C_DELAY);
    }
}

/**
 * @brief 接收一个字节
 * @param Soft_I2C I2C结构体指针
 * @param ack_flag 是否发送 ack 确认,0 表示发送 ack,1 表示发送 nack
 * @return uint8_t 接收的字节
 * */
static uint8_t Soft_I2C_ReceiveByte(Soft_I2C_t *i2c, uint8_t ack_flag)
{
    uint8_t data = 0;

    /* 主机释放 SDA,交给从机驱动 */
    Soft_I2C_SDA_H(i2c);

    for (uint8_t i = 0; i < 8; i++)
    {
        data <<= 1;

        /* 数据建立时间 */
        delay_us(SOFT_I2C_DELAY);
        if (Soft_I2C_SCL_H_Wait(i2c))
            break; /* 等待 SCL 引脚高电平,若超时则退出循环 */
        delay_us(SOFT_I2C_DELAY);

        if (Soft_I2C_SDA_Read(i2c))
            data |= 0x01;

        Soft_I2C_SCL_L(i2c);
        delay_us(SOFT_I2C_DELAY);
    }

    /* 发送 ack 确认 */
    if (ack_flag)
        Soft_I2C_Send_NACK(i2c);
    else
        Soft_I2C_Send_ACK(i2c);

    return data;
}

/**
 * @brief 发送多个字节
 * @param Soft_I2C I2C结构体指针
 * @param dev_addr 从机地址
 * @param reg_addr 寄存器地址
 * @param data 要发送的数据指针
 * @param len 数据长度
 * @return Sensor_Status_t SENSOR_OK 发送成功，其他值表示失败原因
 * */
Sensor_Status_t Soft_I2C_SendBytes(Soft_I2C_t *i2c, uint8_t dev_addr, uint8_t reg_addr, uint8_t *data, uint8_t len)
{
    Sensor_Status_t ret = SENSOR_OK;

    if ((i2c == NULL) || ((data == NULL) && (len > 0U)))
    {
        return SENSOR_ERR_PARAM;
    }
    if (Soft_I2C_Lock(i2c) == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    Soft_I2C_Start(i2c);

    /* 发送设备地址 */
    Soft_I2C_SendByte(i2c, dev_addr << 1);
    if (Soft_I2C_Wait_Ack(i2c))
    {
        ret = SENSOR_ERR_I2C;
        goto out;
    }

    /* 发送寄存器地址 */
    Soft_I2C_SendByte(i2c, reg_addr);
    if (Soft_I2C_Wait_Ack(i2c))
    {
        ret = SENSOR_ERR_I2C;
        goto out;
    }

    /* 发送数据 */
    while (len--)
    {
        Soft_I2C_SendByte(i2c, *data++);
        if (Soft_I2C_Wait_Ack(i2c))
        {
            ret = SENSOR_ERR_I2C;
            goto out;
        }
    }

out:
    Soft_I2C_Stop(i2c);

    Soft_I2C_Unlock(i2c);

    return ret;
}

/**
 * @brief 接收多个字节
 * @param Soft_I2C I2C结构体指针
 * @param dev_addr 从机地址
 * @param reg_addr 寄存器地址
 * @param data 接收的数据指针
 * @param len 数据长度
 * @return Sensor_Status_t SENSOR_OK 接收成功，其他值表示失败原因
 * */
Sensor_Status_t Soft_I2C_ReceiveBytes(Soft_I2C_t *i2c, uint8_t dev_addr, uint8_t reg_addr, uint8_t *data, uint8_t len)
{
    Sensor_Status_t ret = SENSOR_OK;

    if (len == 0U)
    {
        return SENSOR_OK;
    }

    if ((i2c == NULL) || (data == NULL))
    {
        return SENSOR_ERR_PARAM;
    }
    if (Soft_I2C_Lock(i2c) == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    Soft_I2C_Start(i2c);

    /* 设备地址 + 写 */
    Soft_I2C_SendByte(i2c, dev_addr << 1);
    if (Soft_I2C_Wait_Ack(i2c))
    {
        ret = SENSOR_ERR_I2C;
        goto out;
    }

    /* 寄存器地址 */
    Soft_I2C_SendByte(i2c, reg_addr);
    if (Soft_I2C_Wait_Ack(i2c))
    {
        ret = SENSOR_ERR_I2C;
        goto out;
    }

    /* 重启,设备地址 + 读 */
    Soft_I2C_Start(i2c);
    Soft_I2C_SendByte(i2c, (dev_addr << 1) | 0x01);
    if (Soft_I2C_Wait_Ack(i2c))
    {
        ret = SENSOR_ERR_I2C;
        goto out;
    }

    for (uint8_t i = 0; i < len; i++)
        *data++ = Soft_I2C_ReceiveByte(i2c, i == (len - 1U) ? 1U : 0U);

out:
    Soft_I2C_Stop(i2c);

    Soft_I2C_Unlock(i2c);

    return ret;
}

/** @brief 直接读取从机字节，不发送寄存器地址 */
Sensor_Status_t Soft_I2C_ReceiveBytesDirect(Soft_I2C_t *i2c, uint8_t dev_addr, uint8_t *data, uint8_t len)
{
    Sensor_Status_t ret = SENSOR_OK;

    if (len == 0U)
    {
        return SENSOR_OK;
    }

    if ((i2c == NULL) || (data == NULL))
    {
        return SENSOR_ERR_PARAM;
    }
    if (Soft_I2C_Lock(i2c) == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    Soft_I2C_Start(i2c);

    /* 发送读地址。 */
    Soft_I2C_SendByte(i2c, (uint8_t)((dev_addr << 1) | 0x01U));
    if (Soft_I2C_Wait_Ack(i2c))
    {
        ret = SENSOR_ERR_I2C;
        goto out;
    }

    for (uint8_t i = 0; i < len; i++)
    {
        *data++ = Soft_I2C_ReceiveByte(i2c, i == (len - 1U) ? 1U : 0U);
    }

out:
    Soft_I2C_Stop(i2c);
    Soft_I2C_Unlock(i2c);
    return ret;
}
