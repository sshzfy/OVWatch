#include "mpu6050.h"
#include "sensor_i2c.h"

#include "inv_mpu.h"
#include "inv_mpu_dmp_motion_driver.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <stdbool.h>
#include <stdio.h>
#include <math.h>

static SemaphoreHandle_t s_mpu_mutex = NULL; // MPU6050 设备事务锁

static uint8_t MPU_CreateMutex(void)
{
    if ((s_mpu_mutex == NULL) && (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        s_mpu_mutex = xSemaphoreCreateMutex();
    }

    return (s_mpu_mutex != NULL) ? 1U : 0U;
}

static uint8_t MPU_Lock(void)
{
    if (s_mpu_mutex == NULL)
    {
        return 0U;
    }

    return (xSemaphoreTake(s_mpu_mutex, portMAX_DELAY) == pdTRUE) ? 1U : 0U;
}

static void MPU_Unlock(void)
{
    if (s_mpu_mutex != NULL)
    {
        (void)xSemaphoreGive(s_mpu_mutex);
    }
}

/* ================ DMP 实现 ================ */

static signed char s_gyro_orientation[9] = {-1, 0, 0,
                                            0, -1, 0,
                                            0, 0, 1}; // DMP 方向矩阵

/**
 * @brief 将方向矩阵转换为标量
 * @param row 方向矩阵的一行
 * @return unsigned short 标量值
 */
static unsigned short inv_row_2_scalar(const signed char *row)
{
    unsigned short b;

    if (row[0] > 0)
        b = 0;
    else if (row[0] < 0)
        b = 4;
    else if (row[1] > 0)
        b = 1;
    else if (row[1] < 0)
        b = 5;
    else if (row[2] > 0)
        b = 2;
    else if (row[2] < 0)
        b = 6;
    else
        b = 7; // error

    return b;
}

static unsigned short inv_orientation_matrix_to_scalar(const signed char *mtx)
{
    unsigned short scalar;

    /*
        XYZ 010_001_000 Identity Matrix
        XZY 001_010_000
        YXZ 010_000_001
        YZX 000_010_001
        ZXY 001_000_010
        ZYX 000_001_010
    */

    scalar = inv_row_2_scalar(mtx);
    scalar |= inv_row_2_scalar(mtx + 3) << 3;
    scalar |= inv_row_2_scalar(mtx + 6) << 6;

    return scalar;
}

/**
 * @brief 运行自检
 * @return bool true 成功，false 失败
 */
static bool run_self_test(void)
{
    int ret;
    long gyro[3], accel[3];

    ret = mpu_run_self_test(gyro, accel);
    /* 按位判断自检结果：bit0=陀螺, bit1=加速度计, bit2=磁力计 */
    if ((ret & 0x3) == 0x3)
    {
        /* 自检通过 */
        float gyro_sens;
        unsigned short accel_sens;
        mpu_get_gyro_sens(&gyro_sens);
        gyro[0] = (long)(gyro[0] * gyro_sens);
        gyro[1] = (long)(gyro[1] * gyro_sens);
        gyro[2] = (long)(gyro[2] * gyro_sens);
        dmp_set_gyro_bias(gyro);
        mpu_get_accel_sens(&accel_sens);
        accel[0] = (long)(accel[0] * accel_sens);
        accel[1] = (long)(accel[1] * accel_sens);
        accel[2] = (long)(accel[2] * accel_sens);
        dmp_set_accel_bias(accel);
    }
    else
    {
        /* 自检失败：打印原始位掩码便于定位（bit0=陀螺, bit1=加速度计） */
        // DBG_PRINTF("[MPU] self test raw = 0x%X (bit0=gyro, bit1=accel)\n", ret);
        return false;
    }

    return true;
}

/**
 * @brief 初始化 MPU DMP
 * @return Sensor_Status_t SENSOR_OK 成功，其他值见 sensor_status.h
 */
Sensor_Status_t MPU_DMP_Init(void)
{
    int ret;
    Sensor_Status_t result = SENSOR_OK;
    struct int_param_s int_param = {0};
    uint8_t id = 0;
    uint8_t cfg = 0;

    /* 公共传感器总线必须由 TaskInit 预先初始化。 */
    if ((SensorI2C_Get()->mutex == NULL) || (MPU_CreateMutex() == 0U))
    {
        return SENSOR_ERR_MUTEX;
    }

    /* 初始化全程持有 MPU 设备锁：
     * 防止其他任务在“加载固件 / 配置 FIFO”过程中调用 MPU_DMP_GetData，
     * 避免初始化配置与 FIFO 读取交错。锁顺序固定为设备锁 -> 总线锁。 */
    if (MPU_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    /* 检查 WHO_AM_I, 确认器件在位 */
    if (Soft_I2C_ReceiveBytes(SensorI2C_Get(), MPU6050_ADDR, WHO_AM_I, &id, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if (id != MPU6050_PRODUCT_ID)
    {
        result = SENSOR_ERR_ID;
        goto exit;
    }

    /* 初始化 MPU */
    ret = mpu_init(&int_param);
    if (ret != 0)
    {
        // DBG_PRINTF("[MPU]Init failed\n");
        result = MPU_ERR_DEVICE_INIT;
        goto exit;
    }

    /* 设置传感器 */
    ret = mpu_set_sensors(INV_XYZ_GYRO | INV_XYZ_ACCEL);
    if (ret != 0)
    {
        // DBG_PRINTF("[MPU]Set Sensors failed\n");
        result = MPU_ERR_SENSOR_ENABLE;
        goto exit;
    }

    /* 配置 FIFO */
    ret = mpu_configure_fifo(INV_XYZ_GYRO | INV_XYZ_ACCEL);
    if (ret != 0)
    {
        // DBG_PRINTF("[MPU]Configure FIFO failed\n");
        result = MPU_ERR_FIFO_CONFIG;
        goto exit;
    }

    /* 设置采样率 */
    ret = mpu_set_sample_rate(DEFAULT_MPU_HZ);
    if (ret != 0)
    {
        // DBG_PRINTF("[MPU]Set Sample Rate failed\n");
        result = MPU_ERR_SAMPLE_RATE;
        goto exit;
    }

    /* 加载 DMP 固件 */
    ret = dmp_load_motion_driver_firmware();
    if (ret != 0)
    {
        // DBG_PRINTF("[MPU]Load Motion Driver failed\n");
        result = MPU_ERR_DMP_FIRMWARE;
        goto exit;
    }

    /* 设置陀螺仪方向 */
    ret = dmp_set_orientation(inv_orientation_matrix_to_scalar(s_gyro_orientation));
    if (ret != 0)
    {
        // DBG_PRINTF("[MPU]Set Orientation failed\n");
        result = MPU_ERR_ORIENTATION;
        goto exit;
    }

    /* 启用 DMP 功能 */
    ret = dmp_enable_feature(DMP_FEATURE_6X_LP_QUAT | DMP_FEATURE_TAP |
                             DMP_FEATURE_ANDROID_ORIENT | DMP_FEATURE_SEND_RAW_ACCEL |
                             DMP_FEATURE_SEND_CAL_GYRO | DMP_FEATURE_GYRO_CAL);
    if (ret != 0)
    {
        // DBG_PRINTF("[MPU]Enable Feature failed\n");
        result = MPU_ERR_DMP_FEATURE;
        goto exit;
    }

    /* 设置输出速率 */
    ret = dmp_set_fifo_rate(DEFAULT_MPU_HZ);
    if (ret != 0)
    {
        // DBG_PRINTF("[MPU]Set FIFO Rate failed\n");
        result = MPU_ERR_DMP_RATE;
        goto exit;
    }

    /* 使能 DMP */
    ret = mpu_set_dmp_state(1);
    if (ret != 0)
    {
        // DBG_PRINTF("[MPU]Set DMP State failed\n");
        result = MPU_ERR_DMP_ENABLE;
        goto exit;
    }

    /* 运行自检
     * 必须放在 mpu_set_dmp_state(1) 之后。
     * mpu_run_self_test() 内部会重新配置陀螺/加速度计的量程并采样，
     * 若在 DMP 使能之前执行，会与已加载的DMP 配置相互干扰，导致自检结果异常。 */
    if (!run_self_test())
    {
        // DBG_PRINTF("[MPU]Self Test failed\n");
        result = MPU_ERR_SELF_TEST; /* !待处理，自检失败退化，不使用DMP */
        goto exit;
    }

    /* 显式设置 DLPF（DLPF值会在上面调用链中被更改） */
    mpu_set_lpf(42);
    Soft_I2C_ReceiveBytes(SensorI2C_Get(), MPU6050_ADDR, 0x1A, &cfg, 1); /* 直接读 CONFIG 寄存器 */
    // DBG_PRINTF("[MPU] CONFIG = 0x%02X (expect: 0x03 = 42Hz)\n", cfg);

exit:
    MPU_Unlock();
    return result;
}

/**
 * @brief 获取 MPU 的原始数据和姿态数据
 * @param raw_data 原始数据指针，用于存储加速度计和陀螺仪数据
 * @param attitude_data 姿态数据指针，用于存储四元数数据
 * @return Sensor_Status_t SENSOR_OK 成功，其他值见 sensor_status.h
 */
Sensor_Status_t MPU_DMP_GetData(MPU_RawData_t *raw_data, MPU_AttitudeData_t *attitude_data)
{
    float q0 = 1.0f, q1 = 0.0f, q2 = 0.0f, q3 = 0.0f;
    short gyro[3] = {0};  // 陀螺仪数据
    short accel[3] = {0}; // 加速度数据
    long quat[4] = {0};   // 四元数数据
    unsigned long timestamp;
    short sensors;
    unsigned char more;
    int ret;

    if ((raw_data == NULL) && (attitude_data == NULL))
        return SENSOR_ERR_PARAM;

    /* 互斥锁未创建时直接返回错误，避免无保护地读取 FIFO。 */
    if (s_mpu_mutex == NULL)
        return SENSOR_ERR_MUTEX;

    if (MPU_Lock() == 0U)
        return SENSOR_ERR_MUTEX;
    ret = dmp_read_fifo(gyro, accel, quat, &timestamp, &sensors, &more);
    MPU_Unlock();
    if (ret != 0)
    {
        /* eMPL 约定:
         *   ret ==  0  成功
         *   ret == -1  当前 FIFO 无数据(不是错误)
         *   其他       真错误 */
        if (ret == -1)
        {
            return SENSOR_ERR_NOT_READY;
        }

        return MPU_ERR_FIFO_READ;
    }

    if (raw_data)
    {
        /* 处理加速度数据 */
        if (sensors & INV_XYZ_ACCEL)
        {
            raw_data->accel_x = accel[0];
            raw_data->accel_y = accel[1];
            raw_data->accel_z = accel[2];
        }
        /* 处理陀螺仪数据 */
        if (sensors & INV_XYZ_GYRO)
        {
            raw_data->gyro_x = gyro[0];
            raw_data->gyro_y = gyro[1];
            raw_data->gyro_z = gyro[2];
            /* ±2000dps 时灵敏度 16.4 LSB/(°/s) */
            float gx = (float)gyro[0] / 16.4f;
            float gy = (float)gyro[1] / 16.4f;
            float gz = (float)gyro[2] / 16.4f;
            /* 一阶低通 IIR 滤波 */
            static float s_gyro_lpf_x = 0.0f, s_gyro_lpf_y = 0.0f, s_gyro_lpf_z = 0.0f;
            static uint8_t s_lpf_first_sample = 1; // 首次采样直接赋初值
            if (s_lpf_first_sample)
            {
                s_gyro_lpf_x = gx;
                s_gyro_lpf_y = gy;
                s_gyro_lpf_z = gz;
                s_lpf_first_sample = 0;
            }
            s_gyro_lpf_x = ALPHA * gx + (1.0f - ALPHA) * s_gyro_lpf_x;
            s_gyro_lpf_y = ALPHA * gy + (1.0f - ALPHA) * s_gyro_lpf_y;
            s_gyro_lpf_z = ALPHA * gz + (1.0f - ALPHA) * s_gyro_lpf_z;

            raw_data->gyro_dps_x = s_gyro_lpf_x;
            raw_data->gyro_dps_y = s_gyro_lpf_y;
            raw_data->gyro_dps_z = s_gyro_lpf_z;
        }
    }
    if (attitude_data)
    {
        /* 将四元数转换为欧拉角 */
        if (sensors & INV_WXYZ_QUAT)
        {
            q0 = (float)quat[0] / Q30;
            q1 = (float)quat[1] / Q30;
            q2 = (float)quat[2] / Q30;
            q3 = (float)quat[3] / Q30;

            /* roll (x) */
            attitude_data->roll = atan2f(2.0f * q2 * q3 + 2.0f * q0 * q1, 1.0f - 2.0f * q1 * q1 - 2.0f * q2 * q2) * RAD_TO_DEG;
            /* pitch (y) */
            {
                float sin_pitch = -2.0f * q1 * q3 + 2.0f * q0 * q2;
                if (sin_pitch > 1.0f)
                    sin_pitch = 1.0f;
                if (sin_pitch < -1.0f)
                    sin_pitch = -1.0f;
                attitude_data->pitch = asinf(sin_pitch) * RAD_TO_DEG;
            }
            /* yaw (z) */
            attitude_data->yaw = atan2f(2.0f * (q1 * q2 + q0 * q3), q0 * q0 + q1 * q1 - q2 * q2 - q3 * q3) * RAD_TO_DEG;
        }
    }

    return SENSOR_OK;
}
