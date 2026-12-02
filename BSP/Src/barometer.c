#include "barometer.h"
#include "sensor_i2c.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <stdbool.h>

/* 当前配置：4 Hz，压力 64 倍过采样，温度单次过采样 */
#define SPL06_PRESSURE_RATE SPL06_P_RATE_4           // 压力采样率 4 Hz
#define SPL06_PRESSURE_PRECISION SPL06_PRC_64TIMES   // 压力过采样率 64 倍过采样
#define SPL06_TEMPERATURE_RATE SPL06_T_RATE_4        // 温度采样率 4 Hz
#define SPL06_TEMPERATURE_PRECISION SPL06_PRC_SINGLE // 温度过采样率 单次过采样

/* 过采样大于 8 倍时，结果必须右移；本配置只需打开压力移位 */
#define SPL06_CFG_VALUE SPL06_CFG_P_SHIFT

#define SPL06_KP 1040384.0f
#define SPL06_KT 524288.0f

#define SPL06_INIT_READY_MASK ((uint8_t)(SPL06_STATUS_COEF_RDY | SPL06_STATUS_SENSOR_RDY)) // 初始化完成状态位
#define SPL06_DATA_READY_MASK ((uint8_t)(SPL06_STATUS_TMP_RDY | SPL06_STATUS_PRS_RDY))     // 数据就绪状态位
#define SPL06_READY_TIMEOUT_MS 100U                                                        // 数据就绪超时时间 100 ms
#define SPL06_READY_POLL_MS 2U                                                             // 数据就绪轮询时间 2 ms

static SPL06_Data_t spl06_data = {0};
static SemaphoreHandle_t spl06_mutex = NULL;
static bool s_initialized = false;

static uint8_t SPL06_CreateMutex(void)
{
    if ((spl06_mutex == NULL) && (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        spl06_mutex = xSemaphoreCreateMutex();
    }

    return (spl06_mutex != NULL) ? 1U : 0U;
}

static uint8_t SPL06_Lock(void)
{
    if (spl06_mutex == NULL)
    {
        return 0U;
    }

    return (xSemaphoreTake(spl06_mutex, portMAX_DELAY) == pdTRUE) ? 1U : 0U;
}

static void SPL06_Unlock(void)
{
    if (spl06_mutex != NULL)
    {
        (void)xSemaphoreGive(spl06_mutex);
    }
}

/** @brief 对任意位宽的二补码数做符号扩展 */
static int32_t SPL06_SignExtend(uint32_t value, uint8_t bits)
{
    const uint32_t sign = 1UL << (bits - 1U);

    if ((value & sign) != 0U)
    {
        return (int32_t)value - (int32_t)(1UL << bits);
    }

    return (int32_t)value;
}

/** @brief 解析 16 位有符号系数 */
static int16_t SPL06_Get16(uint8_t msb, uint8_t lsb)
{
    uint32_t value = ((uint32_t)msb << 8) | (uint32_t)lsb;

    return (int16_t)SPL06_SignExtend(value, 16U);
}

/** @brief 解析 24 位有符号测量值 */
static int32_t SPL06_Get24(uint8_t msb, uint8_t mid, uint8_t lsb)
{
    uint32_t value = ((uint32_t)msb << 16) | ((uint32_t)mid << 8) | (uint32_t)lsb;

    return SPL06_SignExtend(value, 24U);
}

/** @brief 解析 18 字节校准系数 */
static void SPL06_ParseCoefficients(const uint8_t *raw)
{
    uint32_t c0_raw = ((uint32_t)raw[0] << 4) | ((uint32_t)raw[1] >> 4);
    uint32_t c1_raw = (((uint32_t)raw[1] & 0x0FU) << 8) | (uint32_t)raw[2];
    uint32_t c00_raw = ((uint32_t)raw[3] << 12) |
                       ((uint32_t)raw[4] << 4) |
                       ((uint32_t)raw[5] >> 4);
    uint32_t c10_raw = (((uint32_t)raw[5] & 0x0FU) << 16) |
                       ((uint32_t)raw[6] << 8) |
                       (uint32_t)raw[7];

    spl06_data.c0 = (int16_t)SPL06_SignExtend(c0_raw, 12U);
    spl06_data.c1 = (int16_t)SPL06_SignExtend(c1_raw, 12U);
    spl06_data.c00 = SPL06_SignExtend(c00_raw, 20U);
    spl06_data.c10 = SPL06_SignExtend(c10_raw, 20U);
    spl06_data.c01 = SPL06_Get16(raw[8], raw[9]);
    spl06_data.c11 = SPL06_Get16(raw[10], raw[11]);
    spl06_data.c20 = SPL06_Get16(raw[12], raw[13]);
    spl06_data.c21 = SPL06_Get16(raw[14], raw[15]);
    spl06_data.c30 = SPL06_Get16(raw[16], raw[17]);
}

/** @brief 轮询等待 MEAS_CFG 中的指定状态位 */
static Sensor_Status_t SPL06_WaitForStatus(uint8_t mask, uint32_t timeout_ms)
{
    TickType_t start_tick = xTaskGetTickCount();

    for (;;)
    {
        uint8_t status = 0U;

        if (Soft_I2C_ReceiveBytes(SensorI2C_Get(), SPL06_ADDR, SPL06_MEAS_CFG, &status, 1U) != SENSOR_OK)
        {
            return SENSOR_ERR_I2C;
        }

        if ((status & mask) == mask)
        {
            return SENSOR_OK;
        }

        if ((uint32_t)(xTaskGetTickCount() - start_tick) >= (uint32_t)pdMS_TO_TICKS(timeout_ms))
        {
            return SENSOR_ERR_NOT_READY;
        }

        vTaskDelay(pdMS_TO_TICKS(SPL06_READY_POLL_MS));
    }
}

/** @brief 写一个 8 位寄存器 */
static Sensor_Status_t SPL06_WriteRegister(uint8_t reg_addr, uint8_t value)
{
    if (Soft_I2C_SendBytes(SensorI2C_Get(), SPL06_ADDR, reg_addr, &value, 1U) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    return SENSOR_OK;
}

Sensor_Status_t SPL06_Init(void)
{
    Sensor_Status_t result = SENSOR_OK;
    Soft_I2C_t *i2c = SensorI2C_Get();
    uint8_t id = 0U;
    uint8_t coef_data[18] = {0};
    uint8_t standby_cfg = SPL06_MODE_STANDBY;                                                     // 待机模式
    uint8_t pressure_config = (uint8_t)(SPL06_PRESSURE_RATE | SPL06_PRESSURE_PRECISION);          // 压力配置
    uint8_t temperature_config = (uint8_t)(SPL06_TEMPERATURE_RATE | SPL06_TEMPERATURE_PRECISION); // 温度配置
    uint8_t meas_config = SPL06_MODE_CONTINUOUS_BOTH;                                             // 连续测量模式

    if ((SensorI2C_Get() == NULL) || (SensorI2C_Get()->mutex == NULL) ||
        (SPL06_CreateMutex() == 0U))
    {
        return SENSOR_ERR_MUTEX;
    }
    if (SPL06_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    s_initialized = false;

    /* 等自检和校准系数加载完成，手册最大值约为 40 ms */
    result = SPL06_WaitForStatus(SPL06_INIT_READY_MASK, SPL06_READY_TIMEOUT_MS);
    if (result != SENSOR_OK)
    {
        goto exit;
    }

    /** @brief 检查产品 ID */
    if (Soft_I2C_ReceiveBytes(i2c, SPL06_ADDR, SPL06_ID_REG, &id, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if ((id & SPL06_PRODUCT_ID_MASK) != SPL06_PRODUCT_ID_VALUE)
    {
        result = SENSOR_ERR_ID;
        goto exit;
    }

    /* 读取校准系数 */
    if (Soft_I2C_ReceiveBytes(i2c, SPL06_ADDR, SPL06_COEF, coef_data, (uint8_t)sizeof(coef_data)) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    SPL06_ParseCoefficients(coef_data);

    /* 重新初始化时先进入待机，再完整写入配置 */
    if (Soft_I2C_SendBytes(i2c, SPL06_ADDR, SPL06_MEAS_CFG, &standby_cfg, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if (SPL06_WriteRegister(SPL06_CFG_REG, SPL06_CFG_VALUE) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if (Soft_I2C_SendBytes(i2c, SPL06_ADDR, SPL06_PRS_CFG, &pressure_config, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if (Soft_I2C_SendBytes(i2c, SPL06_ADDR, SPL06_TEMP_CFG, &temperature_config, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if (Soft_I2C_SendBytes(i2c, SPL06_ADDR, SPL06_MEAS_CFG, &meas_config, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }

    s_initialized = true;

exit:
    SPL06_Unlock();
    return result;
}

/** @brief 读取原始数据 */
static Sensor_Status_t SPL06_ReadRawDataLocked(void)
{
    uint8_t status = 0U;
    Soft_I2C_t *i2c = SensorI2C_Get();
    uint8_t rawdata_buf[6] = {0};

    if (s_initialized == false)
    {
        return SENSOR_ERR_NOT_INITIALIZED;
    }

    if (Soft_I2C_ReceiveBytes(i2c, SPL06_ADDR, SPL06_MEAS_CFG, &status, 1U) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    if ((status & SPL06_DATA_READY_MASK) != SPL06_DATA_READY_MASK)
    {
        return SENSOR_ERR_NOT_READY;
    }

    if (Soft_I2C_ReceiveBytes(i2c, SPL06_ADDR, SPL06_PRS_B2, rawdata_buf, (uint8_t)sizeof(rawdata_buf)) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    spl06_data.pressure_raw = SPL06_Get24(rawdata_buf[0], rawdata_buf[1], rawdata_buf[2]);
    spl06_data.temperature_raw = SPL06_Get24(rawdata_buf[3], rawdata_buf[4], rawdata_buf[5]);

    return SENSOR_OK;
}

/** @brief 计算补偿值 */
static void SPL06_CompDataLocked(void)
{
    float p = (float)spl06_data.pressure_raw / SPL06_KP;
    float t = (float)spl06_data.temperature_raw / SPL06_KT;
    float pcomp = (float)spl06_data.c00 +
                  p * ((float)spl06_data.c10 +
                       p * ((float)spl06_data.c20 +
                            p * (float)spl06_data.c30)) +
                  t * ((float)spl06_data.c01 +
                       p * ((float)spl06_data.c11 +
                            p * (float)spl06_data.c21));
    float tcomp = (float)spl06_data.c0 * 0.5f + (float)spl06_data.c1 * t;

    spl06_data.pressure_comp = pcomp;
    spl06_data.temperature_comp = tcomp;
}

Sensor_Status_t SPL06_Read(SPL06_Data_t *data)
{
    Sensor_Status_t result;

    if (data == NULL)
    {
        return SENSOR_ERR_PARAM;
    }
    if (SPL06_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    result = SPL06_ReadRawDataLocked();
    if (result == SENSOR_OK)
    {
        SPL06_CompDataLocked();
        *data = spl06_data;
    }

    SPL06_Unlock();

    return result;
}
