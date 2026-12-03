#include "bl24c02f.h"
#include "soft_i2c.h"
#include "main.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <stdbool.h>

static Soft_I2C_t s_eeprom_i2c =
    {
        .scl_gpio = EEPROM_SCL_GPIO_Port,
        .sda_gpio = EEPROM_SDA_GPIO_Port,
        .scl_pin = EEPROM_SCL_Pin,
        .sda_pin = EEPROM_SDA_Pin,
        .mutex = NULL,
};

static SemaphoreHandle_t s_eeprom_mutex = NULL; // EEPROM 事务锁

static uint8_t BL24C02F_CreateMutex(void)
{
    if ((s_eeprom_mutex == NULL) && (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        s_eeprom_mutex = xSemaphoreCreateMutex();
    }

    Soft_I2C_MutexCreate(&s_eeprom_i2c);

    return ((s_eeprom_mutex != NULL) && (s_eeprom_i2c.mutex != NULL)) ? 1U : 0U;
}

static uint8_t BL24C02F_Lock(void)
{
    if (s_eeprom_mutex == NULL)
    {
        return 0U;
    }

    return (xSemaphoreTake(s_eeprom_mutex, portMAX_DELAY) == pdTRUE) ? 1U : 0U;
}

static void BL24C02F_Unlock(void)
{
    if (s_eeprom_mutex != NULL)
    {
        (void)xSemaphoreGive(s_eeprom_mutex);
    }
}

/** @brief 校验访问范围，避免地址加法溢出和越界访问 */
static bool BL24C02F_ValidateRange(uint16_t addr, uint16_t len)
{
    if (len == 0U)
    {
        return true;
    }
    if (addr >= BL24C02F_TOTAL_SIZE)
    {
        return false;
    }

    return len <= (uint16_t)(BL24C02F_TOTAL_SIZE - addr);
}

/** @brief 计算当前写入或读取可以覆盖到页尾的字节数 */
static uint8_t BL24C02F_BytesToPageEnd(uint16_t addr, uint16_t len)
{
    uint16_t bytes_to_end = BL24C02F_PAGE_SIZE - (addr % BL24C02F_PAGE_SIZE);

    if (bytes_to_end > len)
    {
        bytes_to_end = len;
    }

    return (uint8_t)bytes_to_end;
}

/** @brief 初始化 EEPROM 驱动 */
Sensor_Status_t BL24C02F_Init(void)
{
    if ((s_eeprom_mutex != NULL) && (s_eeprom_i2c.mutex != NULL))
    {
        return SENSOR_OK;
    }

    Soft_I2C_Init(&s_eeprom_i2c);
    if (BL24C02F_CreateMutex() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    return SENSOR_OK;
}

/** @brief 从任意地址写入任意长度数据，自动按 16 字节页切分 */
Sensor_Status_t BL24C02F_Program(uint16_t addr, const uint8_t *data, uint16_t len)
{
    Sensor_Status_t ret = SENSOR_OK;
    uint8_t bytes_to_write;

    if (((data == NULL) && (len > 0U)) || (!BL24C02F_ValidateRange(addr, len)))
    {
        return SENSOR_ERR_PARAM;
    }
    if (len == 0U)
    {
        return SENSOR_OK;
    }

    if (BL24C02F_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    while (len > 0U)
    {
        bytes_to_write = BL24C02F_BytesToPageEnd(addr, len);

        ret = Soft_I2C_SendBytes(&s_eeprom_i2c, BL24C02F_ADDR, (uint8_t)addr,
                                 (uint8_t *)data, bytes_to_write);
        if (ret != SENSOR_OK)
        {
            break;
        }

        addr += bytes_to_write;
        data += bytes_to_write;
        len -= bytes_to_write;

        vTaskDelay(pdMS_TO_TICKS(BL24C02F_WRITE_CYCLE_MS)); /* 等待内部写周期结束 */
    }

    BL24C02F_Unlock();
    return ret;
}

/** @brief 写入一个完整 EEPROM 页 */
Sensor_Status_t BL24C02F_ProgramPage(uint8_t page, const uint8_t *data)
{
    if ((page >= BL24C02F_PAGE_COUNT) || (data == NULL))
    {
        return SENSOR_ERR_PARAM;
    }

    return BL24C02F_Program((uint16_t)page * BL24C02F_PAGE_SIZE, data, BL24C02F_PAGE_SIZE);
}

/** @brief 从任意地址读取任意长度数据 */
Sensor_Status_t BL24C02F_Read(uint16_t addr, uint8_t *data, uint16_t len)
{
    Sensor_Status_t ret = SENSOR_OK;
    uint8_t bytes_to_read;

    if (((data == NULL) && (len > 0U)) || (!BL24C02F_ValidateRange(addr, len)))
    {
        return SENSOR_ERR_PARAM;
    }
    if (len == 0U)
    {
        return SENSOR_OK;
    }

    if (BL24C02F_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    while (len > 0U)
    {
        bytes_to_read = BL24C02F_BytesToPageEnd(addr, len);

        ret = Soft_I2C_ReceiveBytes(&s_eeprom_i2c, BL24C02F_ADDR, (uint8_t)addr,
                                    data, bytes_to_read);
        if (ret != SENSOR_OK)
        {
            break;
        }

        addr += bytes_to_read;
        data += bytes_to_read;
        len -= bytes_to_read;
    }

    BL24C02F_Unlock();
    return ret;
}

/** @brief 读取一个完整 EEPROM 页 */
Sensor_Status_t BL24C02F_ReadPage(uint8_t page, uint8_t *data)
{
    if ((page >= BL24C02F_PAGE_COUNT) || (data == NULL))
    {
        return SENSOR_ERR_PARAM;
    }

    return BL24C02F_Read((uint16_t)page * BL24C02F_PAGE_SIZE, data, BL24C02F_PAGE_SIZE);
}
