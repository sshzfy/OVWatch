#include "aht21.h"
#include "delay.h"

#include "FreeRTOS.h"
#include "task.h"

SemaphoreHandle_t aht21_mutex = NULL; // AHT 事务锁

#define AHT_LOCK()                                      \
    do                                                  \
    {                                                   \
        if (aht21_mutex)                                \
            xSemaphoreTake(aht21_mutex, portMAX_DELAY); \
    } while (0)
#define AHT_UNLOCK()                     \
    do                                   \
    {                                    \
        if (aht21_mutex)                 \
            xSemaphoreGive(aht21_mutex); \
    } while (0)

/** @brief  创建 AHT 事务锁，并确保共享总线锁已经创建 */
void AHT_CreateMutex(void)
{
    if (aht21_mutex == NULL && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING)
        aht21_mutex = xSemaphoreCreateMutex();

    Soft_I2C_MutexCreate(&sensor_i2c);
}

/** @brief  删除 AHT 事务锁 */
void AHT_MutexDelete(void)
{
    if (aht21_mutex != NULL)
    {
        vSemaphoreDelete(aht21_mutex);
        aht21_mutex = NULL;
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

static uint8_t AHT_ReadStatus(uint8_t *status)
{
    return Soft_I2C_ReceiveBytes(&sensor_i2c, AHT21_ADDR, AHT21_CMD_READ_STATUS, status, 1);
}

uint8_t AHT_Init(void)
{
    uint8_t result = 0U;
    uint8_t status = 0U;
    uint8_t init_cmd[2] = {0x08, 0x00}; // 初始化参数

    Soft_I2C_Init(&sensor_i2c);
    AHT_CreateMutex();

    if (aht21_mutex == NULL)
        return AHT_ERR_MUTEX;

    AHT_LOCK();

    vTaskDelay(pdMS_TO_TICKS(40)); /* AHT21 要求上电后 40ms */

    /* 读取状态字，检查校准状态 */
    if (AHT_ReadStatus(&status) != 0)
    {
        result = 1U;
        goto exit;
    }

    /* 未校准则发送初始化命令 */
    if ((status & AHT21_STATUS_CAL) == 0)
    {
        if (Soft_I2C_SendBytes(&sensor_i2c, AHT21_ADDR, AHT21_CMD_INIT, init_cmd, 2) != 0)
        {
            result = 2U;
            goto exit;
        }
        vTaskDelay(pdMS_TO_TICKS(10)); /* 等待初始化完成 */
    }

exit:
    AHT_UNLOCK();
    return result;
}

uint8_t AHT_ReadData(AHT_Data_t *data)
{
    uint8_t result = 0U;
    uint8_t trig_cmd[2] = {0x33, 0x00}; // 测量参数
    uint8_t rawdata_buf[7] = {0};       // 1字节状态 + 5字节数据 + 1字节CRC
    uint8_t status = 0U;
    uint32_t raw_hum = 0U;
    uint32_t raw_temp = 0U;
    uint8_t wait_cnt = 0U;

    if (data == NULL)
        return 1U;

    if (aht21_mutex == NULL)
        return AHT_ERR_MUTEX;

    AHT_LOCK();

    /* 发送触发测量命令 */
    if (Soft_I2C_SendBytes(&sensor_i2c, AHT21_ADDR, AHT21_CMD_MEASURE, trig_cmd, 2) != 0)
    {
        result = 1U;
        goto exit;
    }

    /* 等待测量完成(80ms)，读取状态字确定测量完成 */
    vTaskDelay(pdMS_TO_TICKS(80));
    while (wait_cnt < 12U)
    {
        if (AHT_ReadStatus(&status) != 0)
        {
            result = 2U;
            goto exit;
        }
        if ((status & AHT21_STATUS_BUSY) == 0)
            break; /* 测量完成 */
        vTaskDelay(pdMS_TO_TICKS(10));
        wait_cnt++;
    }
    if (wait_cnt >= 12U)
    {
        result = 3U;
        goto exit;
    }

    /* 读取完整数据：0x71 命令后连续读 7 字节（状态 + 5 字节数据 + CRC） */
    if (Soft_I2C_ReceiveBytes(&sensor_i2c, AHT21_ADDR, AHT21_CMD_READ_STATUS, rawdata_buf, 7) != 0)
    {
        result = 4U;
        goto exit;
    }

    /* CRC 数据校验 */
    if (AHT_CRC8(rawdata_buf, 6) != rawdata_buf[6])
    {
        result = 5U;
        goto exit;
    }

    /* 温湿度原始数据 */
    raw_hum = ((uint32_t)rawdata_buf[1] << 12) | ((uint32_t)rawdata_buf[2] << 4) | ((rawdata_buf[3] >> 4) & 0x0F); // 湿度：buf[1]8位 + buf[2]8位 + buf[3]高4位
    raw_temp = ((uint32_t)(rawdata_buf[3] & 0x0F) << 16) | ((uint32_t)rawdata_buf[4] << 8) | rawdata_buf[5];       // 温度：buf[3]低4位 + buf[4]8位 + buf[5]8位

    /* 转换为物理值 */
    data->humidity = (float)raw_hum / AHT21_FACTOR * 100.0f;
    data->temperature = (float)raw_temp / AHT21_FACTOR * 200.0f - 50.0f;

exit:
    AHT_UNLOCK();
    return result;
}

uint8_t AHT_SoftReset(void)
{
    uint8_t result = 0U;

    if (aht21_mutex == NULL)
        return AHT_ERR_MUTEX;

    AHT_LOCK();

    if (Soft_I2C_SendBytes(&sensor_i2c, AHT21_ADDR, AHT21_CMD_SOFTRESET, NULL, 0) != 0)
    {
        result = 1U;
        goto exit;
    }
    vTaskDelay(pdMS_TO_TICKS(20)); /* 复位完成等待时间 */

exit:
    AHT_UNLOCK();
    return result;
}
