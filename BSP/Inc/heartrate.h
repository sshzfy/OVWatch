#ifndef __HEARTRATE_H__
#define __HEARTRATE_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#include "sensor_status.h"

#define EM7028_ADDR                     0x24U // 7 位 I2C 地址
#define EM7028_PRODUCT_ID_VALUE         0x36U // PID 寄存器固定值

/* ================ 寄存器地址 ================ */
#define EM7028_REG_PID                   0x00U // 产品 ID
#define EM7028_REG_CONFIGURE             0x01U // HRS1/HRS2 使能
#define EM7028_REG_INTERRUPT             0x02U // 中断标志与持久时间
#define EM7028_REG_HRS_LT_LOW            0x03U // 低阈值低字节
#define EM7028_REG_HRS_LT_HIGH           0x04U // 低阈值高字节
#define EM7028_REG_HRS_HT_LOW            0x05U // 高阈值低字节
#define EM7028_REG_HRS_HT_HIGH           0x06U // 高阈值高字节
#define EM7028_REG_LED_CAL               0x07U // HRS2 LED 电流校准
#define EM7028_REG_HRS2_OFFSET           0x08U // HRS2 直流偏移补偿
#define EM7028_REG_HRS2_CTRL             0x09U // HRS2 时序控制
#define EM7028_REG_HRS2_GAIN_CTRL        0x0AU // HRS2 增益和像素选择
#define EM7028_REG_HRS1_CTRL             0x0DU // HRS1 增益、量程、周期和分辨率
#define EM7028_REG_INT_CTRL              0x0EU // 中断控制和 HRS2 LED 电流
#define EM7028_REG_SOFT_RESET            0x0FU // 写任意值触发软件复位
#define EM7028_REG_HRS2_DATA0            0x20U // HRS2_DATA0 低字节，后续寄存器连续排列
#define EM7028_REG_HRS1_DATA0            0x28U // HRS1_DATA0 低字节，后续寄存器连续排列

#define EM7028_HRS_DATA_BYTES            8U // 四个 16 位通道，共 8 字节
#define EM7028_HRS1_DATA_BYTES           EM7028_HRS_DATA_BYTES
#define EM7028_SOFT_RESET_VALUE          0x01U

/* ================ CONFIGURE 位定义 ================ */
#define EM7028_CFG_DEFAULT               0x07U // 数据手册保留位默认值
#define EM7028_CFG_HRS2_EN               0x80U
#define EM7028_CFG_HRS1_EN               0x08U
#define EM7028_CFG_HRS_MODE_MASK         (EM7028_CFG_HRS1_EN | EM7028_CFG_HRS2_EN)

/* ================ INTERRUPT 位定义 ================ */
#define EM7028_INT_HRS2_FLAG             0x80U
#define EM7028_INT_HRS2_PERSIST_MASK     0x60U
#define EM7028_INT_HRS1_FLAG             0x08U
#define EM7028_INT_HRS1_PERSIST_MASK     0x06U
#define EM7028_INT_SOURCE_HRS1           0x01U

/* ================ HRS1_CTRL 位定义 ================ */
#define EM7028_HRS1_GAIN_MASK            0x80U
#define EM7028_HRS1_GAIN_1               0x00U
#define EM7028_HRS1_GAIN_5               0x80U
#define EM7028_HRS1_RANGE_MASK           0x40U
#define EM7028_HRS1_RANGE_1              0x00U
#define EM7028_HRS1_RANGE_8              0x40U
#define EM7028_HRS1_FREQ_MASK            0x38U
#define EM7028_HRS1_FREQ_1_5625MS        0x00U
#define EM7028_HRS1_FREQ_3_125MS         0x08U
#define EM7028_HRS1_FREQ_6_25MS          0x10U
#define EM7028_HRS1_FREQ_12_5MS          0x18U
#define EM7028_HRS1_FREQ_25MS            0x20U
#define EM7028_HRS1_FREQ_50MS            0x28U
#define EM7028_HRS1_FREQ_100MS           0x30U
#define EM7028_HRS1_FREQ_200MS           0x38U
#define EM7028_HRS1_RES_MASK             0x06U
#define EM7028_HRS1_RES_10BIT            0x00U
#define EM7028_HRS1_RES_12BIT            0x02U
#define EM7028_HRS1_RES_14BIT            0x04U
#define EM7028_HRS1_RES_16BIT            0x06U
#define EM7028_HRS1_MODE                 0x01U // 1 = HRS1 心率模式，0 = IR 模式

/* 高精度主动测量：增益 5、量程 8、25 ms、16 bit、HRS1 模式。 */
#define EM7028_HRS1_CONFIG_HIGH_PRECISION                               \
    (EM7028_HRS1_GAIN_5 | EM7028_HRS1_RANGE_8 | EM7028_HRS1_FREQ_25MS | \
     EM7028_HRS1_RES_16BIT | EM7028_HRS1_MODE)
#define EM7028_HRS1_CONFIG_DEFAULT EM7028_HRS1_CONFIG_HIGH_PRECISION

/* ================ INT_CTRL 位定义 ================ */
#define EM7028_INT_CTRL_ENABLE           0x80U
#define EM7028_INT_MODE1                 0x40U
#define EM7028_INT_MODE2                 0x20U
#define EM7028_INT_MODE3                 0x10U
#define EM7028_HRS2_CURRENT_MASK         0x07U
#define EM7028_HRS2_CURRENT_2_5MA        0x00U

/* ================ HRS2 控制位定义 ================ */
#define EM7028_HRS2_MODE_PULSE           0x80U // 1 = 按 WAIT_TIME 脉冲测量
#define EM7028_HRS2_WAIT_MASK            0x70U
#define EM7028_HRS2_WAIT_0MS             0x00U
#define EM7028_HRS2_WAIT_1_5625MS        0x10U
#define EM7028_HRS2_WAIT_6_25MS          0x20U
#define EM7028_HRS2_WAIT_25MS            0x30U
#define EM7028_HRS2_WAIT_100MS           0x40U
#define EM7028_HRS2_WAIT_400MS           0x50U
#define EM7028_HRS2_WAIT_1_6S            0x60U
#define EM7028_HRS2_WAIT_6_4S            0x70U
#define EM7028_HRS2_LED_WIDTH_MASK       0x0CU
#define EM7028_HRS2_LED_WIDTH_8          0x00U
#define EM7028_HRS2_LED_WIDTH_32         0x04U
#define EM7028_HRS2_LED_WIDTH_128        0x08U
#define EM7028_HRS2_LED_WIDTH_512        0x0CU
#define EM7028_HRS2_LED_COUNT_MASK       0x03U
#define EM7028_HRS2_LED_COUNT_1          0x00U
#define EM7028_HRS2_LED_COUNT_4          0x01U
#define EM7028_HRS2_LED_COUNT_16         0x02U
#define EM7028_HRS2_LED_COUNT_64         0x03U
#define EM7028_HRS2_GAIN_MASK            0x80U
#define EM7028_HRS2_GAIN_1               0x00U
#define EM7028_HRS2_GAIN_10              0x80U
#define EM7028_HRS2_POS_MASK             0x7FU

#define EM7028_HRS2_CONFIG_DEFAULT       0x40U // 芯片复位后的默认 HRS2 配置

/* 低功耗后台测量：1.6 s 周期、128 count 脉宽、每周期 1 次。 */
#define EM7028_HRS2_CONFIG_LOW_POWER                                   \
    (EM7028_HRS2_MODE_PULSE | EM7028_HRS2_WAIT_1_6S |                  \
     EM7028_HRS2_LED_WIDTH_128 | EM7028_HRS2_LED_COUNT_1)

/* 低功耗模式使用全部像素、增益 10，并与 HRS2_CONFIG_LOW_POWER 配套。 */
#define EM7028_HRS2_GAIN_CONFIG_LOW_POWER \
    (EM7028_HRS2_GAIN_10 | EM7028_HRS2_POS_MASK)

    /* ================ 心率工作模式 ================ */
    typedef enum
    {
        HEARTRATE_MODE_NONE = 0U,        // 两路均关闭，最低功耗
        HEARTRATE_MODE_LOW_POWER,        // HRS2 脉冲模式，后台低功耗测量
        HEARTRATE_MODE_HIGH_PRECISION    // HRS1 连续模式，主动高精度测量
    } HeartRate_Mode_t;

    /* ================ 心率原始数据结构体 ================ */
    typedef struct
    {
        HeartRate_Mode_t mode; // 本帧数据来自 HRS1 或 HRS2
        uint16_t data0;        // 各个通道均为 16 位 ADC 原始计数值
        uint16_t data1;
        uint16_t data2;
        uint16_t data3;
    } HeartRate_Data_t;

    Sensor_Status_t HeartRate_Init(void);
    Sensor_Status_t HeartRate_Start(HeartRate_Mode_t mode);
    Sensor_Status_t HeartRate_Stop(void);
    HeartRate_Mode_t HeartRate_GetMode(void);
    Sensor_Status_t HeartRate_ReadData(HeartRate_Data_t *data);
    Sensor_Status_t HeartRate_LedEnabled(bool enabled);
    Sensor_Status_t HeartRate_SoftReset(void);

#ifdef __cplusplus
}
#endif

#endif /* __HEARTRATE_H__ */
