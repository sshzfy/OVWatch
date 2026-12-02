#include "heartrate.h"
#include "sensor_i2c.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "main.h"

#include <stdbool.h>

#define HEART_RATE_POWER_ON_DELAY_MS 10U
#define HEART_RATE_RESET_DELAY_MS 10U
#define HEART_RATE_LED_SETTLE_MS 50U // 开灯后等待两次 25 ms HRS1 转换
#define HEART_RATE_HRS1_START_MS 30U // HRS1 使能后等待首个有效结果
#define HEART_RATE_HRS2_START_MS 10U // HRS2 使能后等待首个脉冲结果

static SemaphoreHandle_t s_heartrate_mutex = NULL;
static bool s_initialized = false;
static bool s_led_enabled = false;
static HeartRate_Mode_t s_mode = HEARTRATE_MODE_NONE;

static uint8_t HeartRate_CreateMutex(void)
{
    if ((s_heartrate_mutex == NULL) && (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        s_heartrate_mutex = xSemaphoreCreateMutex();
    }

    return (s_heartrate_mutex != NULL) ? 1U : 0U;
}

static uint8_t HeartRate_Lock(void)
{
    if (s_heartrate_mutex == NULL)
    {
        return 0U;
    }

    return (xSemaphoreTake(s_heartrate_mutex, portMAX_DELAY) == pdTRUE) ? 1U : 0U;
}

static void HeartRate_Unlock(void)
{
    if (s_heartrate_mutex != NULL)
    {
        (void)xSemaphoreGive(s_heartrate_mutex);
    }
}

/** @brief 四颗外部绿光 LED，高电平点亮 */
static void HeartRate_LedApply(bool enabled)
{
    HAL_GPIO_WritePin(LED_EN_GPIO_Port, LED_EN_Pin,
                      (enabled == true) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    s_led_enabled = enabled;
}

static Sensor_Status_t HeartRate_WriteRegister(Soft_I2C_t *i2c, uint8_t reg_addr, uint8_t value)
{
    if ((i2c == NULL) || (i2c->mutex == NULL))
    {
        return SENSOR_ERR_MUTEX;
    }

    if (Soft_I2C_SendBytes(i2c, EM7028_ADDR, reg_addr, &value, 1U) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    return SENSOR_OK;
}

static Sensor_Status_t HeartRate_ReadRegister(Soft_I2C_t *i2c, uint8_t reg_addr, uint8_t *value)
{
    if ((i2c == NULL) || (i2c->mutex == NULL))
    {
        return SENSOR_ERR_MUTEX;
    }
    if (value == NULL)
    {
        return SENSOR_ERR_PARAM;
    }

    if (Soft_I2C_ReceiveBytes(i2c, EM7028_ADDR, reg_addr, value, 1U) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    return SENSOR_OK;
}

/** @brief 在 CONFIGURE 中只保留一种 HRS 模式，并回读确认 */
static Sensor_Status_t HRSx_Set(Soft_I2C_t *i2c, bool hrs1_enabled, bool hrs2_enabled)
{
    Sensor_Status_t result;
    uint8_t configure_value = 0U;
    uint8_t readback_value = 0U;
    uint8_t expected_mode;

    result = HeartRate_ReadRegister(i2c, EM7028_REG_CONFIGURE, &configure_value);
    if (result != SENSOR_OK)
    {
        return result;
    }

    configure_value &= (uint8_t)~EM7028_CFG_HRS_MODE_MASK; // 清除 HRS 模式位位
    expected_mode = 0U;

    /* 使用 HRS1 模式 */
    if (hrs1_enabled == true)
    {
        configure_value |= EM7028_CFG_HRS1_EN;
        expected_mode |= EM7028_CFG_HRS1_EN;
    }
    /* 使用 HRS2 模式 */
    if (hrs2_enabled == true)
    {
        configure_value |= EM7028_CFG_HRS2_EN;
        expected_mode |= EM7028_CFG_HRS2_EN;
    }

    /* 写入配置寄存器并回读确认模式 */
    result = HeartRate_WriteRegister(i2c, EM7028_REG_CONFIGURE, configure_value);
    if (result != SENSOR_OK)
    {
        return result;
    }
    result = HeartRate_ReadRegister(i2c, EM7028_REG_CONFIGURE, &readback_value);
    if (result != SENSOR_OK)
    {
        return result;
    }
    if ((readback_value & EM7028_CFG_HRS_MODE_MASK) != expected_mode)
    {
        return SENSOR_ERR_READBACK;
    }

    return SENSOR_OK;
}

/** @brief 关闭 HRS1/HRS2 和外部 LED */
static Sensor_Status_t HRSx_LED_Disable(Soft_I2C_t *i2c)
{
    Sensor_Status_t result;

    HeartRate_LedApply(false);
    s_mode = HEARTRATE_MODE_NONE;
    result = HRSx_Set(i2c, false, false);

    return result;
}

/** @brief 初始化 EM7028，但不选择 HRS1 或 HRS2 */
Sensor_Status_t HeartRate_Init(void)
{
    Sensor_Status_t result = SENSOR_OK;
    Soft_I2C_t *i2c = SensorI2C_Get();
    uint8_t product_id = 0U;

    if ((i2c == NULL) || (i2c->mutex == NULL) || (HeartRate_CreateMutex() == 0U))
    {
        return SENSOR_ERR_MUTEX;
    }
    if (HeartRate_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    s_initialized = false;
    s_mode = HEARTRATE_MODE_NONE;
    HeartRate_LedApply(false); /* 关闭外部 LED */

    /* 等待电源稳定并软复位，清除芯片中可能残留的模式配置 */
    vTaskDelay(pdMS_TO_TICKS(HEART_RATE_POWER_ON_DELAY_MS));
    result = HeartRate_WriteRegister(i2c, EM7028_REG_SOFT_RESET, EM7028_SOFT_RESET_VALUE);
    if (result != SENSOR_OK)
    {
        goto exit;
    }
    vTaskDelay(pdMS_TO_TICKS(HEART_RATE_RESET_DELAY_MS));

    /* 验证产品 ID */
    result = HeartRate_ReadRegister(i2c, EM7028_REG_PID, &product_id);
    if (result != SENSOR_OK)
    {
        goto exit;
    }
    if (product_id != EM7028_PRODUCT_ID_VALUE)
    {
        result = SENSOR_ERR_ID;
        goto exit;
    }

    /* 关闭两路测量 */
    result = HRSx_Set(i2c, false, false);
    if (result != SENSOR_OK)
    {
        goto exit;
    }

    /* 关闭中断，不使用中断模式 */
    result = HeartRate_WriteRegister(i2c, EM7028_REG_INT_CTRL, 0U);
    if (result != SENSOR_OK)
    {
        goto exit;
    }
    result = HeartRate_WriteRegister(i2c, EM7028_REG_INTERRUPT, 0U);
    if (result != SENSOR_OK)
    {
        goto exit;
    }

    s_initialized = true;

exit:
    if (result != SENSOR_OK)
    {
        HeartRate_LedApply(false);
        s_mode = HEARTRATE_MODE_NONE;
        s_initialized = false;
    }

    HeartRate_Unlock();
    return result;
}

/** @brief 选择并启动低功耗 HRS2 或高精度 HRS1 模式 */
Sensor_Status_t HeartRate_Start(HeartRate_Mode_t mode)
{
    Sensor_Status_t result;
    Soft_I2C_t *i2c = SensorI2C_Get();
    uint8_t readback_value = 0U;

    if ((mode != HEARTRATE_MODE_LOW_POWER) && (mode != HEARTRATE_MODE_HIGH_PRECISION))
    {
        return SENSOR_ERR_PARAM;
    }
    if ((i2c == NULL) || (i2c->mutex == NULL) || (HeartRate_CreateMutex() == 0U))
    {
        return SENSOR_ERR_MUTEX;
    }
    if (HeartRate_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }
    if (s_initialized == false)
    {
        result = SENSOR_ERR_NOT_INITIALIZED;
        goto exit;
    }

    /* 切换模式前先关闭两路测量，防止 HRS1/HRS2 同时工作 */
    result = HRSx_LED_Disable(i2c);
    if (result != SENSOR_OK)
    {
        goto exit;
    }

    /* 配置高精度 HRS1 模式 */
    if (mode == HEARTRATE_MODE_HIGH_PRECISION)
    {
        result = HeartRate_WriteRegister(i2c, EM7028_REG_HRS1_CTRL, EM7028_HRS1_CONFIG_HIGH_PRECISION);
        if (result != SENSOR_OK)
        {
            goto exit;
        }

        result = HeartRate_ReadRegister(i2c, EM7028_REG_HRS1_CTRL, &readback_value);
        if (result != SENSOR_OK)
        {
            goto exit;
        }
        if (readback_value != EM7028_HRS1_CONFIG_HIGH_PRECISION)
        {
            result = SENSOR_ERR_READBACK;
            goto exit;
        }

        result = HeartRate_WriteRegister(i2c, EM7028_REG_INT_CTRL, 0U);
        if (result != SENSOR_OK)
        {
            goto exit;
        }
        result = HeartRate_WriteRegister(i2c, EM7028_REG_INTERRUPT, 0U);
        if (result != SENSOR_OK)
        {
            goto exit;
        }

        /* 高精度主动测量点亮外部四颗绿光 LED */
        HeartRate_LedApply(true);
        vTaskDelay(pdMS_TO_TICKS(HEART_RATE_LED_SETTLE_MS));

        result = HRSx_Set(i2c, true, false);
        if (result != SENSOR_OK)
        {
            goto exit;
        }
        vTaskDelay(pdMS_TO_TICKS(HEART_RATE_HRS1_START_MS));
    }
    /* 配置低功耗 HRS2 模式 */
    else
    {
        result = HeartRate_WriteRegister(i2c, EM7028_REG_HRS2_OFFSET, 0U);
        if (result != SENSOR_OK)
        {
            goto exit;
        }
        result = HeartRate_WriteRegister(i2c, EM7028_REG_HRS2_GAIN_CTRL, EM7028_HRS2_GAIN_CONFIG_LOW_POWER);
        if (result != SENSOR_OK)
        {
            goto exit;
        }
        result = HeartRate_WriteRegister(i2c, EM7028_REG_HRS2_CTRL, EM7028_HRS2_CONFIG_LOW_POWER);
        if (result != SENSOR_OK)
        {
            goto exit;
        }

        result = HeartRate_ReadRegister(i2c, EM7028_REG_HRS2_CTRL, &readback_value);
        if (result != SENSOR_OK)
        {
            goto exit;
        }
        if (readback_value != EM7028_HRS2_CONFIG_LOW_POWER)
        {
            result = SENSOR_ERR_I2C;
            goto exit;
        }

        result = HeartRate_WriteRegister(i2c, EM7028_REG_INT_CTRL, EM7028_HRS2_CURRENT_2_5MA);
        if (result != SENSOR_OK)
        {
            goto exit;
        }
        result = HeartRate_WriteRegister(i2c, EM7028_REG_INTERRUPT, 0U);
        if (result != SENSOR_OK)
        {
            goto exit;
        }

        /* 低功耗模式不打开外部 LED，依靠 HRS2 自身脉冲时序 */
        HeartRate_LedApply(false);
        result = HRSx_Set(i2c, false, true);
        if (result != SENSOR_OK)
        {
            goto exit;
        }
        vTaskDelay(pdMS_TO_TICKS(HEART_RATE_HRS2_START_MS));
    }

    s_mode = mode;

exit:
    if (result != SENSOR_OK)
    {
        HeartRate_LedApply(false);
        s_mode = HEARTRATE_MODE_NONE;
        (void)HRSx_Set(i2c, false, false);
    }

    HeartRate_Unlock();
    return result;
}

/** @brief 关闭两路测量和外部 LED */
Sensor_Status_t HeartRate_Stop(void)
{
    Sensor_Status_t result;
    Soft_I2C_t *i2c = SensorI2C_Get();

    if ((i2c == NULL) || (i2c->mutex == NULL))
    {
        return SENSOR_ERR_MUTEX;
    }
    if (HeartRate_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    if (s_initialized == false)
    {
        HeartRate_LedApply(false);
        s_mode = HEARTRATE_MODE_NONE;
        result = SENSOR_ERR_NOT_INITIALIZED;
    }
    else
    {
        result = HRSx_LED_Disable(i2c);
    }

    HeartRate_Unlock();
    return result;
}

/** @brief 返回当前工作模式 */
HeartRate_Mode_t HeartRate_GetMode(void)
{
    HeartRate_Mode_t mode = HEARTRATE_MODE_NONE;

    if ((HeartRate_Lock() != 0U))
    {
        if (s_initialized == true)
        {
            mode = s_mode;
        }
        HeartRate_Unlock();
    }

    return mode;
}

/** @brief 读取当前模式下的四个原始通道，寄存器按低字节在前排列 */
Sensor_Status_t HeartRate_ReadData(HeartRate_Data_t *data)
{
    Sensor_Status_t result;
    Soft_I2C_t *i2c = SensorI2C_Get();
    HeartRate_Data_t sample = {0};
    uint8_t raw[EM7028_HRS_DATA_BYTES] = {0};
    uint8_t data_start_register;
    HeartRate_Mode_t current_mode;

    if (data == NULL)
    {
        return SENSOR_ERR_PARAM;
    }
    if ((i2c == NULL) || (i2c->mutex == NULL))
    {
        return SENSOR_ERR_MUTEX;
    }
    if (HeartRate_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    if (s_initialized == false)
    {
        result = SENSOR_ERR_NOT_INITIALIZED;
        goto exit;
    }

    current_mode = s_mode;
    if (current_mode == HEARTRATE_MODE_NONE)
    {
        result = SENSOR_ERR_NOT_READY;
        goto exit;
    }

    data_start_register = (current_mode == HEARTRATE_MODE_HIGH_PRECISION)
                              ? EM7028_REG_HRS1_DATA0
                              : EM7028_REG_HRS2_DATA0;

    if (Soft_I2C_ReceiveBytes(i2c, EM7028_ADDR, data_start_register, raw,
                              (uint8_t)sizeof(raw)) != SENSOR_OK)
    {
        result = SENSOR_ERR_I2C;
        goto exit;
    }

    sample.mode = current_mode;
    sample.data0 = (uint16_t)(((uint16_t)raw[1] << 8) | raw[0]);
    sample.data1 = (uint16_t)(((uint16_t)raw[3] << 8) | raw[2]);
    sample.data2 = (uint16_t)(((uint16_t)raw[5] << 8) | raw[4]);
    sample.data3 = (uint16_t)(((uint16_t)raw[7] << 8) | raw[6]);
    *data = sample;
    result = SENSOR_OK;

exit:
    HeartRate_Unlock();
    return result;
}

/** @brief 手动控制外部绿光 LED；高精度启动/停止会自动管理该引脚 */
Sensor_Status_t HeartRate_LedEnabled(bool enabled)
{
    Sensor_Status_t result;

    if ((HeartRate_CreateMutex() == 0U))
    {
        return SENSOR_ERR_MUTEX;
    }
    if (HeartRate_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    if (s_initialized == false)
    {
        result = SENSOR_ERR_NOT_INITIALIZED;
    }
    else if (s_led_enabled == enabled)
    {
        result = SENSOR_OK;
    }
    else
    {
        HeartRate_LedApply(enabled);
        if (enabled == true)
        {
            vTaskDelay(pdMS_TO_TICKS(HEART_RATE_LED_SETTLE_MS));
        }
        result = SENSOR_OK;
    }

    HeartRate_Unlock();
    return result;
}

/** @brief 软件复位 EM7028；复位后必须重新初始化 */
Sensor_Status_t HeartRate_SoftReset(void)
{
    Sensor_Status_t result;
    Soft_I2C_t *i2c = SensorI2C_Get();

    if ((i2c == NULL) || (i2c->mutex == NULL) || (HeartRate_CreateMutex() == 0U))
    {
        return SENSOR_ERR_MUTEX;
    }
    if (HeartRate_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    s_initialized = false;
    s_mode = HEARTRATE_MODE_NONE;
    HeartRate_LedApply(false);
    result = HeartRate_WriteRegister(i2c, EM7028_REG_SOFT_RESET, EM7028_SOFT_RESET_VALUE);
    if (result == SENSOR_OK)
    {
        vTaskDelay(pdMS_TO_TICKS(HEART_RATE_RESET_DELAY_MS));
    }

    HeartRate_Unlock();
    return result;
}