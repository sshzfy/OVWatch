#ifndef __BAROMETER_H__
#define __BAROMETER_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>
#include "sensor_status.h"

#define BAROMETER_ADDR              0x76U // SDO 下拉时的 I2C 地址

/* 寄存器 */
#define BAROMETER_PRS_B2            0x00U // 压力原始数据 B2
#define BAROMETER_PRS_B1            0x01U
#define BAROMETER_PRS_B0            0x02U
#define BAROMETER_TEMP_B2           0x03U // 温度原始数据 B2
#define BAROMETER_TEMP_B1           0x04U
#define BAROMETER_TEMP_B0           0x05U
#define BAROMETER_PRS_CFG           0x06U // 压力测量精度、速率配置
#define BAROMETER_TEMP_CFG          0x07U // 温度测量精度、速率配置
#define BAROMETER_MEAS_CFG          0x08U // 工作模式、测量类型、状态位
#define BAROMETER_CFG_REG           0x09U // 中断、FIFO、SPI 和移位配置
#define BAROMETER_INT_STS           0x0AU // 中断状态
#define BAROMETER_FIFO_STS          0x0BU // FIFO 状态
#define BAROMETER_RESET             0x0CU // 软复位、FIFO flush
#define BAROMETER_ID_REG            0x0DU // 产品及版本 ID 寄存器
#define BAROMETER_COEF              0x10U // 校准系数寄存器组（0x10 ~ 0x21）

/* ID 高 4 位为产品 ID，低 4 位为芯片版本 */
#define BAROMETER_PRODUCT_ID_MASK   0xF0U
#define BAROMETER_PRODUCT_ID_VALUE  0x10U

    /* ================ 压力测量速率配置 ================ */
    typedef enum
    {
        BAROMETER_P_RATE_1 = 0x00,
        BAROMETER_P_RATE_2 = 0x10,
        BAROMETER_P_RATE_4 = 0x20,
        BAROMETER_P_RATE_8 = 0x30,
        BAROMETER_P_RATE_16 = 0x40,
        BAROMETER_P_RATE_32 = 0x50,
        BAROMETER_P_RATE_64 = 0x60,
        BAROMETER_P_RATE_128 = 0x70,
    } Barometer_PressureRate_t;

    /* ================ 温度测量速率配置 ================ */
    /* bit7 固定为 1，选择压力 MEMS 元件内部的外部温度传感器 */
    typedef enum
    {
        BAROMETER_T_RATE_1 = 0x80,
        BAROMETER_T_RATE_2 = 0x90,
        BAROMETER_T_RATE_4 = 0xA0,
        BAROMETER_T_RATE_8 = 0xB0,
        BAROMETER_T_RATE_16 = 0xC0,
        BAROMETER_T_RATE_32 = 0xD0,
        BAROMETER_T_RATE_64 = 0xE0,
        BAROMETER_T_RATE_128 = 0xF0,
    } Barometer_TemperatureRate_t;

    /* ================ 过采样配置 ================ */
    typedef enum
    {
        BAROMETER_PRC_SINGLE = 0x00,
        BAROMETER_PRC_2TIMES = 0x01,
        BAROMETER_PRC_4TIMES = 0x02,
        BAROMETER_PRC_8TIMES = 0x03,
        BAROMETER_PRC_16TIMES = 0x04,
        BAROMETER_PRC_32TIMES = 0x05,
        BAROMETER_PRC_64TIMES = 0x06,
        BAROMETER_PRC_128TIMES = 0x07,
    } Barometer_Oversampling_t;

    /* ================ MEAS_CFG 状态位 ================ */
    typedef enum
    {
        BAROMETER_STATUS_COEF_RDY = 1U << 7,
        BAROMETER_STATUS_SENSOR_RDY = 1U << 6,
        BAROMETER_STATUS_TMP_RDY = 1U << 5,
        BAROMETER_STATUS_PRS_RDY = 1U << 4,
    } Barometer_Status_t;

    /* ================ 测量模式 ================ */
    typedef enum
    {
        BAROMETER_MODE_STANDBY = 0x00,
        BAROMETER_MODE_COMMAND_PRESSURE = 0x01,
        BAROMETER_MODE_COMMAND_TEMPERATURE = 0x02,
        BAROMETER_MODE_CONTINUOUS_PRESSURE = 0x05,
        BAROMETER_MODE_CONTINUOUS_TEMPERATURE = 0x06,
        BAROMETER_MODE_CONTINUOUS_BOTH = 0x07,
    } Barometer_MeasurementMode_t;

    /* ================ CFG_REG 位定义 ================ */
    typedef enum
    {
        BAROMETER_CFG_SPI_MODE = 1U << 0,
        BAROMETER_CFG_FIFO_EN = 1U << 1,
        BAROMETER_CFG_P_SHIFT = 1U << 2,
        BAROMETER_CFG_T_SHIFT = 1U << 3,
        BAROMETER_CFG_INT_TMP = 1U << 4,
        BAROMETER_CFG_INT_PRS = 1U << 5,
        BAROMETER_CFG_INT_FIFO = 1U << 6,
        BAROMETER_CFG_INT_HL = 1U << 7,
    } Barometer_ConfigBit_t;


    /* ================ 压力、温度数据 ================ */
    typedef struct
    {
        int16_t c0;
        int16_t c1;
        int32_t c00;
        int32_t c10;
        int16_t c01;
        int16_t c11;
        int16_t c20;
        int16_t c21;
        int16_t c30;
        int32_t pressure_raw;     // 24 位有符号压力原始值
        int32_t temperature_raw;  // 24 位有符号温度原始值
        float pressure_comp;      // 补偿后的压力，单位 Pa
        float temperature_comp;   // 补偿后的温度，单位摄氏度
    } Barometer_Data_t;

    Sensor_Status_t Barometer_Init(void);
    Sensor_Status_t Barometer_Read(Barometer_Data_t *data);

#ifdef __cplusplus
}
#endif

#endif /* __BAROMETER_H__ */
