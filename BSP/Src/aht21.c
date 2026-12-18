#include "aht21.h"
#include "bsp_lock.h"
#include "sensor_i2c.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

static BspLock_t s_aht21_lock;
static bool s_initialized = false;

/* ================ 校验与状态读取 ================ */

static uint8_t AHT_CRC8(const uint8_t *data, uint8_t len)
{
    uint8_t crc = 0xFF;
    for (uint8_t i = 0; i < len; i++)
    {
        crc ^= data[i];
        for (uint8_t j = 0; j < 8; j++)
        {
            crc = (crc & 0x80) ? ((crc << 1) ^ 0x31) : (crc << 1);
        }
    }
    return crc;
}

static Sensor_Status_t AHT_ReadStatus(uint8_t *status)
{
    if (Soft_I2C_ReceiveBytesDirect(SensorI2C_Get(), AHT21_ADDR, status, 1U) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    return SENSOR_OK;
}

/* ================ 初始化与复位 ================ */

/** @brief 初始化 AHT21 传感器
 *  @return Sensor_Status_t SENSOR_OK 成功
 *  @note 锁创建或获取失败时立即返回，不得在无锁状态下访问共享总线。
 */
Sensor_Status_t AHT_Init(void)
{
    Sensor_Status_t result = SENSOR_OK;
    Soft_I2C_t *i2c = SensorI2C_Get();
    uint8_t status = 0U;
    uint8_t init_cmd[2] = {0x08, 0x00}; // 初始化参数

    if ((i2c == NULL) || (i2c->mutex == NULL) || (BspLock_Ensure(&s_aht21_lock) == false))
    {
        return SENSOR_ERR_MUTEX;
    }
    if (BspLock_Take(&s_aht21_lock) == false)
    {
        return SENSOR_ERR_MUTEX;
    }

    s_initialized = false;

    vTaskDelay(pdMS_TO_TICKS(40)); /* AHT21 要求上电后 40ms */

    /* 读取状态字，检查校准状态 */
    if (AHT_ReadStatus(&status) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }

    /* 未校准则发送初始化命令 */
    if ((status & AHT21_STATUS_CAL) == 0)
    {
        if (Soft_I2C_SendBytes(i2c, AHT21_ADDR, AHT21_CMD_INIT, init_cmd, 2U) != SENSOR_OK)
        {
            result = SENSOR_ERR_I2C;
            goto exit;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    s_initialized = true;

exit:
    BspLock_Give(&s_aht21_lock);
    return result;
}

/** @brief 软件复位 AHT21 传感器 */
Sensor_Status_t AHT_SoftReset(void)
{
    Sensor_Status_t result = SENSOR_OK;
    Soft_I2C_t *i2c = SensorI2C_Get();

    if (BspLock_Take(&s_aht21_lock) == false)
        return SENSOR_ERR_MUTEX;

    if (Soft_I2C_SendBytes(i2c, AHT21_ADDR, AHT21_CMD_SOFTRESET, NULL, 0U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    vTaskDelay(pdMS_TO_TICKS(20));

exit:
    BspLock_Give(&s_aht21_lock);
    return result;
}

/* ================ 数据读取 ================ */

Sensor_Status_t AHT_ReadData(AHT_Data_t *data)
{
    Sensor_Status_t result = SENSOR_OK;
    Soft_I2C_t *i2c = SensorI2C_Get();
    uint8_t trig_cmd[2] = {0x33, 0x00}; // 测量参数
    uint8_t rawdata_buf[7] = {0};       // 1字节状态 + 5字节数据 + 1字节CRC
    uint8_t status = 0U;
    uint8_t wait_cnt = 0U;
    uint32_t humidity_raw;
    uint32_t temperature_raw;

    /* 参数与状态检查必须在取锁之前返回，避免释放未持有的锁 */
    if (!s_initialized)
    {
        return SENSOR_ERR_NOT_INITIALIZED;
    }
    if (data == NULL)
    {
        return SENSOR_ERR_PARAM;
    }

    if (BspLock_Take(&s_aht21_lock) == false)
    {
        return SENSOR_ERR_MUTEX;
    }

    /* 发送触发测量命令 */
    if (Soft_I2C_SendBytes(i2c, AHT21_ADDR, AHT21_CMD_MEASURE, trig_cmd, 2U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }

    /* 等待测量完成(80ms)，读取状态字确定测量完成 */
    vTaskDelay(pdMS_TO_TICKS(80));
    while (wait_cnt < 12U)
    {
        if (AHT_ReadStatus(&status) != SENSOR_OK)
        {
            result = SENSOR_ERR_I2C;
            goto exit;
        }
        if ((status & AHT21_STATUS_BUSY) == 0)
            break; /* 测量完成 */
        vTaskDelay(pdMS_TO_TICKS(10));
        wait_cnt++;
    }
    if (wait_cnt >= 12U)
    {
        result = SENSOR_ERR_TIMEOUT;
        goto exit;
    }

    /* 读取完整数据：0x71 命令后连续读 7 字节（状态 + 5 字节数据 + CRC） */
    if (Soft_I2C_ReceiveBytesDirect(i2c, AHT21_ADDR, rawdata_buf, 7U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }

    if (AHT_CRC8(rawdata_buf, 6) != rawdata_buf[6])
    {
        result = SENSOR_ERR_CRC;
        goto exit;
    }

    /* 20 位原始计数：湿度 20 bit，温度 20 bit */
    humidity_raw = ((uint32_t)rawdata_buf[1] << 12) |
                   ((uint32_t)rawdata_buf[2] << 4) |
                   ((uint32_t)(rawdata_buf[3] >> 4) & 0x0FU);
    temperature_raw = ((uint32_t)(rawdata_buf[3] & 0x0FU) << 16) |
                      ((uint32_t)rawdata_buf[4] << 8) |
                      (uint32_t)rawdata_buf[5];

    data->humidity = (float)humidity_raw / AHT21_FACTOR * 100.0f;
    data->temperature = (float)temperature_raw / AHT21_FACTOR * 200.0f - 50.0f;

exit:
    BspLock_Give(&s_aht21_lock);
    return result;
}
