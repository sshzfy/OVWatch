#include "barometer.h"
#include "sensor_i2c.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <stdbool.h>

/* 当前配置：4 Hz，压力 64 倍过采样，温度单次过采样 */
#define BAROMETER_PRESSURE_RATE BAROMETER_P_RATE_4           // 压力采样率 4 Hz
#define BAROMETER_PRESSURE_PRECISION BAROMETER_PRC_64TIMES   // 压力过采样率 64 倍过采样
#define BAROMETER_TEMPERATURE_RATE BAROMETER_T_RATE_4        // 温度采样率 4 Hz
#define BAROMETER_TEMPERATURE_PRECISION BAROMETER_PRC_SINGLE // 温度过采样率 单次过采样

/* 过采样大于 8 倍时，结果必须右移；本配置只需打开压力移位 */
#define BAROMETER_CFG_VALUE BAROMETER_CFG_P_SHIFT

#define BAROMETER_KP 1040384.0f
#define BAROMETER_KT 524288.0f

#define BAROMETER_INIT_READY_MASK ((uint8_t)(BAROMETER_STATUS_COEF_RDY | BAROMETER_STATUS_SENSOR_RDY)) // 初始化完成状态位
#define BAROMETER_DATA_READY_MASK ((uint8_t)(BAROMETER_STATUS_TMP_RDY | BAROMETER_STATUS_PRS_RDY))     // 数据就绪状态位
#define BAROMETER_READY_TIMEOUT_MS 100U                                                                // 数据就绪超时时间 100 ms
#define BAROMETER_READY_POLL_MS 2U                                                                     // 数据就绪轮询时间 2 ms

static Barometer_Data_t barometer_data = {0};
static SemaphoreHandle_t barometer_mutex = NULL;
static bool s_initialized = false;

static uint8_t Barometer_CreateMutex(void)
{
    if ((barometer_mutex == NULL) && (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        barometer_mutex = xSemaphoreCreateMutex();
    }

    return (barometer_mutex != NULL) ? 1U : 0U;
}

static uint8_t Barometer_Lock(void)
{
    if (barometer_mutex == NULL)
    {
        return 0U;
    }

    return (xSemaphoreTake(barometer_mutex, portMAX_DELAY) == pdTRUE) ? 1U : 0U;
}

static void Barometer_Unlock(void)
{
    if (barometer_mutex != NULL)
    {
        (void)xSemaphoreGive(barometer_mutex);
    }
}

/** @brief 对任意位宽的二补码数做符号扩展 */
static int32_t Barometer_SignExtend(uint32_t value, uint8_t bits)
{
    const uint32_t sign = 1UL << (bits - 1U);

    if ((value & sign) != 0U)
    {
        return (int32_t)value - (int32_t)(1UL << bits);
    }

    return (int32_t)value;
}

/** @brief 解析 16 位有符号系数 */
static int16_t Barometer_Get16(uint8_t msb, uint8_t lsb)
{
    uint32_t value = ((uint32_t)msb << 8) | (uint32_t)lsb;

    return (int16_t)Barometer_SignExtend(value, 16U);
}

/** @brief 解析 24 位有符号测量值 */
static int32_t Barometer_Get24(uint8_t msb, uint8_t mid, uint8_t lsb)
{
    uint32_t value = ((uint32_t)msb << 16) | ((uint32_t)mid << 8) | (uint32_t)lsb;

    return Barometer_SignExtend(value, 24U);
}

/** @brief 解析 18 字节校准系数 */
static void Barometer_ParseCoefficients(const uint8_t *raw)
{
    uint32_t c0_raw = ((uint32_t)raw[0] << 4) | ((uint32_t)raw[1] >> 4);
    uint32_t c1_raw = (((uint32_t)raw[1] & 0x0FU) << 8) | (uint32_t)raw[2];
    uint32_t c00_raw = ((uint32_t)raw[3] << 12) |
                       ((uint32_t)raw[4] << 4) |
                       ((uint32_t)raw[5] >> 4);
    uint32_t c10_raw = (((uint32_t)raw[5] & 0x0FU) << 16) |
                       ((uint32_t)raw[6] << 8) |
                       (uint32_t)raw[7];

    barometer_data.c0 = (int16_t)Barometer_SignExtend(c0_raw, 12U);
    barometer_data.c1 = (int16_t)Barometer_SignExtend(c1_raw, 12U);
    barometer_data.c00 = Barometer_SignExtend(c00_raw, 20U);
    barometer_data.c10 = Barometer_SignExtend(c10_raw, 20U);
    barometer_data.c01 = Barometer_Get16(raw[8], raw[9]);
    barometer_data.c11 = Barometer_Get16(raw[10], raw[11]);
    barometer_data.c20 = Barometer_Get16(raw[12], raw[13]);
    barometer_data.c21 = Barometer_Get16(raw[14], raw[15]);
    barometer_data.c30 = Barometer_Get16(raw[16], raw[17]);
}

/** @brief 轮询等待 MEAS_CFG 中的指定状态位 */
static Sensor_Status_t Barometer_WaitForStatus(uint8_t mask, uint32_t timeout_ms)
{
    TickType_t start_tick = xTaskGetTickCount();

    for (;;)
    {
        uint8_t status = 0U;

        if (Soft_I2C_ReceiveBytes(SensorI2C_Get(), BAROMETER_ADDR, BAROMETER_MEAS_CFG, &status, 1U) != SENSOR_OK)
        {
            return SENSOR_ERR_I2C;
        }

        if ((status & mask) == mask)
        {
            return SENSOR_OK;
        }

        if ((uint32_t)(xTaskGetTickCount() - start_tick) >=
            (uint32_t)pdMS_TO_TICKS(timeout_ms))
        {
            return SENSOR_ERR_NOT_READY;
        }

        vTaskDelay(pdMS_TO_TICKS(BAROMETER_READY_POLL_MS));
    }
}

/** @brief 写一个 8 位寄存器 */
static Sensor_Status_t Barometer_WriteRegister(uint8_t reg_addr, uint8_t value)
{
    if (Soft_I2C_SendBytes(SensorI2C_Get(), BAROMETER_ADDR, reg_addr, &value, 1U) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    return SENSOR_OK;
}

Sensor_Status_t Barometer_Init(void)
{
    Sensor_Status_t result = SENSOR_OK;
    uint8_t id = 0U;
    uint8_t coef_data[18] = {0};
    uint8_t standby_cfg = BAROMETER_MODE_STANDBY;                                                         // 待机模式
    uint8_t pressure_config = (uint8_t)(BAROMETER_PRESSURE_RATE | BAROMETER_PRESSURE_PRECISION);          // 压力配置
    uint8_t temperature_config = (uint8_t)(BAROMETER_TEMPERATURE_RATE | BAROMETER_TEMPERATURE_PRECISION); // 温度配置
    uint8_t meas_config = BAROMETER_MODE_CONTINUOUS_BOTH;                                                 // 连续测量模式

    if ((SensorI2C_Get() == NULL) || (SensorI2C_Get()->mutex == NULL) ||
        (Barometer_CreateMutex() == 0U))
    {
        return SENSOR_ERR_MUTEX;
    }
    if (Barometer_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    s_initialized = false;

    /* 等自检和校准系数加载完成，手册最大值约为 40 ms */
    result = Barometer_WaitForStatus(BAROMETER_INIT_READY_MASK, BAROMETER_READY_TIMEOUT_MS);
    if (result != SENSOR_OK)
    {
        goto exit;
    }

    /** @brief 检查产品 ID */
    if (Soft_I2C_ReceiveBytes(SensorI2C_Get(), BAROMETER_ADDR, BAROMETER_ID_REG, &id, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if ((id & BAROMETER_PRODUCT_ID_MASK) != BAROMETER_PRODUCT_ID_VALUE)
    {
        result = SENSOR_ERR_ID;
        goto exit;
    }

    /* 读取校准系数 */
    if (Soft_I2C_ReceiveBytes(SensorI2C_Get(), BAROMETER_ADDR, BAROMETER_COEF, coef_data, (uint8_t)sizeof(coef_data)) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    Barometer_ParseCoefficients(coef_data);

    /* 重新初始化时先进入待机，再完整写入配置 */
    if (Soft_I2C_SendBytes(SensorI2C_Get(), BAROMETER_ADDR, BAROMETER_MEAS_CFG, &standby_cfg, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if (Barometer_WriteRegister(BAROMETER_CFG_REG, BAROMETER_CFG_VALUE) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if (Soft_I2C_SendBytes(SensorI2C_Get(), BAROMETER_ADDR, BAROMETER_PRS_CFG, &pressure_config, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if (Soft_I2C_SendBytes(SensorI2C_Get(), BAROMETER_ADDR, BAROMETER_TEMP_CFG, &temperature_config, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    if (Soft_I2C_SendBytes(SensorI2C_Get(), BAROMETER_ADDR, BAROMETER_MEAS_CFG, &meas_config, 1U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }

    s_initialized = true;

exit:
    Barometer_Unlock();
    return result;
}

/** @brief 读取原始数据 */
static Sensor_Status_t Barometer_ReadRawDataLocked(void)
{
    uint8_t status = 0U;
    uint8_t rawdata_buf[6] = {0};

    if (s_initialized == false)
    {
        return SENSOR_ERR_NOT_INITIALIZED;
    }

    if (Soft_I2C_ReceiveBytes(SensorI2C_Get(), BAROMETER_ADDR, BAROMETER_MEAS_CFG, &status, 1U) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    if ((status & BAROMETER_DATA_READY_MASK) != BAROMETER_DATA_READY_MASK)
    {
        return SENSOR_ERR_NOT_READY;
    }

    if (Soft_I2C_ReceiveBytes(SensorI2C_Get(), BAROMETER_ADDR, BAROMETER_PRS_B2, rawdata_buf, (uint8_t)sizeof(rawdata_buf)) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    barometer_data.pressure_raw = Barometer_Get24(rawdata_buf[0], rawdata_buf[1], rawdata_buf[2]);
    barometer_data.temperature_raw = Barometer_Get24(rawdata_buf[3], rawdata_buf[4], rawdata_buf[5]);

    return SENSOR_OK;
}

/** @brief 计算补偿值 */
static void Barometer_CompDataLocked(void)
{
    float p = (float)barometer_data.pressure_raw / BAROMETER_KP;
    float t = (float)barometer_data.temperature_raw / BAROMETER_KT;
    float pcomp = (float)barometer_data.c00 +
                  p * ((float)barometer_data.c10 +
                       p * ((float)barometer_data.c20 +
                            p * (float)barometer_data.c30)) +
                  t * ((float)barometer_data.c01 +
                       p * ((float)barometer_data.c11 +
                            p * (float)barometer_data.c21));
    float tcomp = (float)barometer_data.c0 * 0.5f + (float)barometer_data.c1 * t;

    barometer_data.pressure_comp = pcomp;
    barometer_data.temperature_comp = tcomp;
}

Sensor_Status_t Barometer_Read(Barometer_Data_t *data)
{
    Sensor_Status_t result;

    if (data == NULL)
    {
        return SENSOR_ERR_PARAM;
    }
    if (Barometer_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    result = Barometer_ReadRawDataLocked();
    if (result == SENSOR_OK)
    {
        Barometer_CompDataLocked();
        *data = barometer_data;
    }

    Barometer_Unlock();
    
    return result;
}
