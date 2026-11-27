#include "task_init.h"
#include "config.h"
#include "aht21.h"
#include "delay.h"
#include "lcd.h"
#include "main.h"
#include "mpu6050.h"
#include "sensor_i2c.h"
#include "task_display.h"
#include "task_sensor.h"
#include "task_input.h"
#include "touch.h"
#include "wdog.h"

#include "FreeRTOS.h"
#include "task.h"

/** @brief LCD 初始化失败时持续闪烁背光，保留原有故障提示行为。 */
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

/** @brief 初始化所有板级硬件并创建后续任务，完成后删除自身。 */
static void TaskInit(void *pvParameters)
{
    uint32_t touch_attempt;          // 触摸初始化尝试次数
    uint8_t sensor_ready_flags = 0U; // 传感器初始化标志位

    (void)pvParameters;

    /* DWT 和看门狗引脚属于启动基础，必须先于其他硬件初始化。 */
    DWT_Init();
    Wdog_Init();
    Wdog_Disable();

    /* 冷启动时给屏幕供电和背光留少量上电稳定时间。 */
    vTaskDelay(pdMS_TO_TICKS(TASK_INIT_POWER_SETTLE_MS));

    if (Lcd_Init() != LCD_OK)
    {
        TaskInit_LcdError();
    }
    Lcd_SetBacklightPercent(TASK_INIT_BACKLIGHT_PERCENT);

    for (touch_attempt = 0U; touch_attempt < TASK_INIT_TOUCH_RETRY_COUNT; touch_attempt++)
    {
        if (Touch_Init() == 0U)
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

    if (SensorI2C_Init() == true)
    {
        if (AHT_Init() == 0U)
        {
            sensor_ready_flags |= TASK_SENSOR_AHT_READY;
        }
        if (MPU_DMP_Init() == 0U)
        {
            sensor_ready_flags |= TASK_SENSOR_MPU_READY;
        }
    }

    /* Input 队列必须先于 Display 的 LVGL 输入设备注册完成创建。 */
    if (!TaskInput_Create())
    {
        Error_Handler();
    }

    if (!TaskDisplay_Create())
    {
        Error_Handler();
    }

    if ((sensor_ready_flags != 0U) && !TaskSensor_Create(sensor_ready_flags))
    {
        Error_Handler();
    }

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
