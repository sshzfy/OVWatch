#include "task_init.h"
#include "config.h"
#include "app_settings.h"
#include "aht21.h"
#include "barometer.h"
#include "bl24c02f.h"
#include "delay.h"
#include "lcd.h"
#include "main.h"
#include "mpu6050.h"
#include "sensor_i2c.h"
#include "task_display.h"
#include "task_motion.h"
#include "task_sensor.h"
#include "task_input.h"
#include "touch.h"
#include "ui_debug.h"
#include "wdog.h"

#include "FreeRTOS.h"
#include "task.h"

/** @brief LCD 初始化失败时持续闪烁背光，保留原有故障提示行为 */
static void TaskInit_LcdError(void)
{
    for (;;)
    {
        Lcd_SetBacklightPercent(TASK_INIT_LCD_ERROR_BRIGHTNESS);
        vTaskDelay(pdMS_TO_TICKS(TASK_INIT_LCD_ERROR_PERIOD_MS));

        Lcd_SetBacklightPercent(0U);
        vTaskDelay(pdMS_TO_TICKS(TASK_INIT_LCD_ERROR_PERIOD_MS));
    }
}

/** @brief 初始化所有板级硬件并创建后续任务，完成后删除自身 */
static void TaskInit(void *pvParameters)
{
    uint32_t touch_attempt;          // 触摸初始化尝试次数
    uint8_t sensor_ready_flags = 0U; // 传感器初始化标志位
    bool mpu_ready = false;          // MPU6050 是否初始化成功

    (void)pvParameters;

    /* DWT 和看门狗引脚属于启动基础，必须先于其他硬件初始化 */
    DWT_Init();
    Wdog_Init();
    Wdog_Disable();

    /* 初始化 LCD，冷启动时给屏幕供电和背光留少量上电稳定时间 */
    vTaskDelay(pdMS_TO_TICKS(TASK_INIT_POWER_SETTLE_MS));
    if (Lcd_Init() != LCD_OK)
    {
        TaskInit_LcdError();
    }
    Lcd_FillColor(0, 0, LCD_WIDTH - 1U, LCD_HEIGHT - 1U, COLOR_BLACK); /* 初始化时填充黑色, 避免显示旧数据 */
    Lcd_SetBacklightPercent(TASK_INIT_BACKLIGHT_PERCENT);

    /* 尝试初始化触摸 */
    for (touch_attempt = 0U; touch_attempt < TASK_INIT_TOUCH_RETRY_COUNT; touch_attempt++)
    {
        if (Touch_Init() == SENSOR_OK)
        {
            break;
        }

        if ((touch_attempt + 1U) < TASK_INIT_TOUCH_RETRY_COUNT)
        {
            vTaskDelay(pdMS_TO_TICKS(TASK_INIT_TOUCH_RETRY_PERIOD_MS));
        }
    }
    if (touch_attempt >= TASK_INIT_TOUCH_RETRY_COUNT)
    {
        Error_Handler();
    }

    /* EEPROM 保存触摸校准与显示设置；失败时各自使用默认值兜底。 */
    (void)BL24C02F_Init();

    /* 加载显示设置，并在初始化阶段立即应用亮度（LCD 已在上方点亮） */
    (void)AppSettings_Load();
    Lcd_SetBacklightPercent(AppSettings_Get()->brightness);

    /* 初始化温湿度、气压和运动传感器 */
    if (SensorI2C_Init() == SENSOR_OK)
    {
        Sensor_Status_t aht_result;
        Sensor_Status_t spl06_result;

        aht_result = AHT_Init();

        if (aht_result == SENSOR_OK)
        {
            sensor_ready_flags |= TASK_SENSOR_AHT_READY;
            UiDebug_ReportError(10U);
        }
        else
        {
            UiDebug_ReportError(50U + (uint32_t)aht_result);
        }

        spl06_result = SPL06_Init();

        if (spl06_result == SENSOR_OK)
        {
            sensor_ready_flags |= TASK_SENSOR_BAROMETER_READY;
            UiDebug_ReportError(13U);
        }
        else
        {
            UiDebug_ReportError(80U + (uint32_t)spl06_result);
        }

        if (MPU_DMP_Init() == SENSOR_OK)
        {
            mpu_ready = true;
        }
        else if (aht_result == SENSOR_OK)
        {
            UiDebug_ReportError(6U);
        }
    }
    else
    {
        UiDebug_ReportError(1U);
    }

    /* Input 队列必须先于 Display 的 LVGL 输入设备注册完成创建 */
    if (!TaskInput_Create())
    {
        Error_Handler();
    }

    if (!TaskDisplay_Create())
    {
        Error_Handler();
    }

    if (sensor_ready_flags != 0U)
    {
        (void)TaskSensor_Create(sensor_ready_flags);
    }

    /* 运动任务独立于温湿度/气压任务，MPU 未就绪时内部直接跳过 */
    (void)TaskMotion_Create(mpu_ready);

    vTaskDelete(NULL);
}

bool TaskInit_Create(void)
{
    if (xTaskCreate(TaskInit, TASK_INIT_NAME, TASK_INIT_STACK_WORDS, NULL, TASK_INIT_PRIORITY, NULL) != pdPASS)
    {
        return false;
    }

    return true;
}
