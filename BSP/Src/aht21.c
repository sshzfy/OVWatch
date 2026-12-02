#include "aht21.h"
#include "sensor_i2c.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

static AHT_Data_t aht21_data = {0};
static SemaphoreHandle_t s_aht21_mutex = NULL;
static bool s_initialized = false;

static uint8_t AHT_CreateMutex(void)
{
    if ((s_aht21_mutex == NULL) && (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        s_aht21_mutex = xSemaphoreCreateMutex();
    }

    return (s_aht21_mutex != NULL) ? 1U : 0U;
}

static uint8_t AHT_Lock(void)
{
    if (s_aht21_mutex == NULL)
    {
        return 0U;
    }

    return (xSemaphoreTake(s_aht21_mutex, portMAX_DELAY) == pdTRUE) ? 1U : 0U;
}

static void AHT_Unlock(void)
{
    if (s_aht21_mutex != NULL)
    {
        (void)xSemaphoreGive(s_aht21_mutex);
    }
}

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

/** @brief 初始化 AHT21 传感器
 *  @return Sensor_Status_t SENSOR_OK 成功
 */
Sensor_Status_t AHT_Init(void)
{
    Sensor_Status_t result = SENSOR_OK;
    Soft_I2C_t *i2c = SensorI2C_Get();
    uint8_t status = 0U;
    uint8_t init_cmd[2] = {0x08, 0x00}; // 初始化参数

    if ((i2c->mutex == NULL) || (AHT_CreateMutex() == 0U))
    {
        result = SENSOR_ERR_MUTEX;
    }
    if (AHT_Lock() == 0U)
    {
        result = SENSOR_ERR_MUTEX;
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
        vTaskDelay(pdMS_TO_TICKS(10)); /* 等待初始化完成 */
    }

    s_initialized = true;

exit:
    AHT_Unlock();
    return result;
}

Sensor_Status_t AHT_ReadData(AHT_Data_t *data)
{
    Sensor_Status_t result = SENSOR_OK;
    Soft_I2C_t *i2c = SensorI2C_Get();
    uint8_t trig_cmd[2] = {0x33, 0x00}; // 测量参数
    uint8_t rawdata_buf[7] = {0};       // 1字节状态 + 5字节数据 + 1字节CRC
    uint8_t status = 0U;
    uint8_t wait_cnt = 0U;

    if (!s_initialized)
    {
        result = SENSOR_ERR_NOT_INITIALIZED;
        goto exit;
    }
    if (data == NULL)
    {
        result = SENSOR_ERR_PARAM;
        goto exit;
    }

    if (AHT_Lock() == 0U)
    {
        result = SENSOR_ERR_MUTEX;
        goto exit;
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

    /* CRC 数据校验 */
    if (AHT_CRC8(rawdata_buf, 6) != rawdata_buf[6])
    {
        result = SENSOR_ERR_CRC;
        goto exit;
    }

    /* 温湿度原始数据 */
    aht21_data.humidity_raw = ((uint32_t)rawdata_buf[1] << 12) | ((uint32_t)rawdata_buf[2] << 4) | ((rawdata_buf[3] >> 4) & 0x0F); // 湿度：buf[1]8位 + buf[2]8位 + buf[3]高4位
    aht21_data.temperature_raw = ((uint32_t)(rawdata_buf[3] & 0x0F) << 16) | ((uint32_t)rawdata_buf[4] << 8) | rawdata_buf[5];     // 温度：buf[3]低4位 + buf[4]8位 + buf[5]8位

    /* 转换为物理值 */
    data->humidity = (float)aht21_data.humidity_raw / AHT21_FACTOR * 100.0f;
    data->temperature = (float)aht21_data.temperature_raw / AHT21_FACTOR * 200.0f - 50.0f;

exit:
    AHT_Unlock();
    return result;
}

Sensor_Status_t AHT_SoftReset(void)
{
    Sensor_Status_t result = SENSOR_OK;
    Soft_I2C_t *i2c = SensorI2C_Get();

    if (AHT_Lock() == 0U)
        return SENSOR_ERR_MUTEX;

    if (Soft_I2C_SendBytes(i2c, AHT21_ADDR, AHT21_CMD_SOFTRESET, NULL, 0U) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }
    vTaskDelay(pdMS_TO_TICKS(20)); /* 复位完成等待时间 */

exit:
    AHT_Unlock();
    return result;
}
