#ifndef __MPU6050_H__
#define __MPU6050_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include "soft_i2c.h"
#include <stdint.h>
#include "semphr.h"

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
/* 错误处理标志 */
#define ERR_MPU_INIT                  -1  // MPU6050 初始化失败
#define ERR_SET_SENSOR                -2  // 设置传感器失败
#define ERR_SET_GYRO_FSR              -3  // 设置陀螺仪量程失败
#define ERR_SET_ACCEL_FSR             -4  // 设置加计量量程失败
#define ERR_SET_LPF                   -5  // 设置低通滤波频率失败
#define ERR_CONFIG_FIFO               -6  // 配置 FIFO 失败
#define ERR_SET_RATE                  -7  // 设置采样率失败
#define ERR_LOAD_MOTION_DRIVER        -8  // 加载运动驱动失败
#define ERR_SET_ORIENTATION           -9  // 设置方向矩阵失败
#define ERR_ENABLE_FEATURE            -10 // 启用功能失败
#define ERR_SET_FIFO_RATE             -11 // 设置 FIFO 采样率失败
#define ERR_CALIBRATE_GYRO            -12 // 校准陀螺仪失败
#define ERR_SELF_TEST                 -13 // 自检失败
#define ERR_DMP_STATE                 -14 // DMP 状态错误
#define ERR_WHO_AM_I                  -15 // WHO_AM_I 失败，确认器件在位失败
/* DMP 状态标志 */
#define MPU_DMP_OK           0  // 读到一帧数据
#define MPU_DMP_EMPTY        1  // FIFO 无数据(正常情况,不是错误)
#define MPU_DMP_ERR          -1 // 真正的读取错误

#define ALPHA             (0.5f)          // 一阶低通 IIR 滤波器滤波系数，处理陀螺仪数据
#define RAD_TO_DEG        (57.3f)         // 弧度转换因子，单位：°/rad
#define Q30               (1073741824.0f) // Q30 定点数转换因子，单位：1/Q30

    /* mpu 原始数据结构体 */
    typedef struct
    {
        int16_t accel_x, accel_y, accel_z;        // 原始 LSB，量程 ±4G
        int16_t gyro_x, gyro_y, gyro_z;           // 原始 LSB，量程 ±2000dps
        float gyro_dps_x, gyro_dps_y, gyro_dps_z; // 陀螺仪数据，单位：°/s
    } mpu_raw_data_t;
    /* mpu 姿态数据结构体 */
    typedef struct
    {
        float roll;  // 横滚角，单位：°
        float pitch; // 俯仰角，单位：°
        float yaw;   // 偏航角，单位：°
    } mpu_attitude_t;

    extern Soft_I2C_t mpu_i2c;          // MPU6050 I2C 实例
    extern SemaphoreHandle_t mpu_mutex; // MPU6050 事务级互斥锁
    
    void MPU_MutexCreate(void);
    int MPU_DMP_Init(void);
    int MPU_DMP_Get_Data(mpu_raw_data_t *raw_data, mpu_attitude_t *attitude_data);

#ifdef __cplusplus
}
#endif

#endif /* __MPU6050_H__ */
