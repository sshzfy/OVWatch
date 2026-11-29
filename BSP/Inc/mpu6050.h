#ifndef __MPU6050_H__
#define __MPU6050_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>
#include "sensor_status.h"

#define MPU6050_ADDR        0x68 // MPU6050 I2C 地址

/* ================ 寄存器地址 ================ */
#define SMPLRT_DIV          0x19 // 陀螺仪采样率，典型值：0x07(125Hz)
#define CONFIGL             0x1A // 低通滤波频率，典型值：0x06(5Hz)
#define GYRO_CONFIG         0x1B // 陀螺仪自检及测量范围，典型值：0x18(不自检，2000deg/s)
#define ACCEL_CONFIG        0x1C // 加速计自检、测量范围及高通滤波频率，典型值：0x01(不自检，2G，5Hz)
/* 加速度计数据 */
#define ACCEL_XOUT_H        0x3B
#define ACCEL_XOUT_L        0x3C
#define ACCEL_YOUT_H        0x3D
#define ACCEL_YOUT_L        0x3E
#define ACCEL_ZOUT_H        0x3F
#define ACCEL_ZOUT_L        0x40
/* 温度数据 */
#define TEMP_OUT_H        0x41
#define TEMP_OUT_L        0x42
/* 陀螺仪数据 */
#define GYRO_XOUT_H        0x43
#define GYRO_XOUT_L        0x44
#define GYRO_YOUT_H        0x45
#define GYRO_YOUT_L        0x46
#define GYRO_ZOUT_H        0x47
#define GYRO_ZOUT_L        0x48
/* 电源管理寄存器 */
#define PWR_MGMT_1        0x6B // 电源管理，典型值：0x00(正常启用)
#define PWR_MGMT_2        0x6C // 电源管理
#define WHO_AM_I          0x75 // IIC地址寄存器(默认数值0x68，只读)
/* 产品ID */
#define MPU6050_PRODUCT_ID        0x68

/* ================ DMP 相关参数 ================ */
#define DEFAULT_MPU_HZ          (100UL)  // 默认采样率，单位：Hz
#define INV_GYRO_FS_2000        (2000UL) // 陀螺仪测量范围，单位：deg/s
#define INV_ACCEL_FS_4          (4UL)    // 加速计测量范围，单位：g
#define INV_LPF_42              (42UL)   // 低通滤波频率，单位：Hz
/* FIFO 数据包 */
#define FIFO_COUNTH              0x72 // FIFO 数据包长度高字节
#define FIFO_COUNTL              0x73 // FIFO 数据包长度低字节
#define MPU6050_FIFO_SIZE        28UL


#define ALPHA             (0.5f)          // 一阶低通 IIR 滤波器滤波系数，处理陀螺仪数据
#define RAD_TO_DEG        (57.3f)         // 弧度转换因子，单位：°/rad
#define Q30               (1073741824.0f) // Q30 定点数转换因子，单位：1/Q30

    /* ================ MPU6050 私有错误码 ================ */
    typedef enum
    {
        MPU_ERR_DEVICE_INIT = SENSOR_ERR_DRIVER_BASE,
        MPU_ERR_SENSOR_ENABLE,
        MPU_ERR_FIFO_CONFIG,
        MPU_ERR_SAMPLE_RATE,
        MPU_ERR_DMP_FIRMWARE,
        MPU_ERR_ORIENTATION,
        MPU_ERR_DMP_FEATURE,
        MPU_ERR_DMP_RATE,
        MPU_ERR_DMP_ENABLE,
        MPU_ERR_SELF_TEST,
        MPU_ERR_FIFO_READ,
    } MPU_ErrorCode_t;

    /*================  mpu 原始数据结构体 ================ */
    typedef struct
    {
        int16_t accel_x, accel_y, accel_z;        // 原始 LSB，量程 ±4G
        int16_t gyro_x, gyro_y, gyro_z;           // 原始 LSB，量程 ±2000dps
        float gyro_dps_x, gyro_dps_y, gyro_dps_z; // 陀螺仪数据，单位：°/s
    } MPU_RawData_t;
    
    /* ================ mpu 姿态数据结构体 ================ */
    typedef struct
    {
        float roll;  // 横滚角，单位：°
        float pitch; // 俯仰角，单位：°
        float yaw;   // 偏航角，单位：°
    } MPU_AttitudeData_t;
    
    Sensor_Status_t MPU_DMP_Init(void);
    Sensor_Status_t MPU_DMP_GetData(MPU_RawData_t *raw_data, MPU_AttitudeData_t *attitude_data);

#ifdef __cplusplus
}
#endif

#endif /* __MPU6050_H__ */
