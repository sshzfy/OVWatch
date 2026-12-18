#include "task_init.h"
#include "config.h"
#include "app_display.h"
#include "app_config.h"
#include "app_info.h"
#include "aht21.h"
#include "barometer.h"
#include "bl24c02f.h"
#include "delay.h"
#include "lcd.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "main.h"
#include "mpu6050.h"
#include "sensor_i2c.h"
#include "task_display.h"
#include "task_motion.h"
#include "task_sensor.h"
#include "task_input.h"
#include "task_datasave.h"
#include "touch.h"
#include "app_touchcal.h"
#include "ui.h"
#include "ui_navigation.h"
#include "ui_home_view.h"
#include "ui_touchcal_view.h"
#include "wdog.h"

#include "FreeRTOS.h"
#include "task.h"

/* ================ 故障提示 ================ */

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

/* ================ 初始化流程 ================ */

/** @brief 初始化所有板级硬件和 LVGL/UI，创建后续任务，完成后删除自身 */
static void TaskInit(void *pvParameters)
{
    uint32_t touch_attempt;          // 触摸初始化尝试次数
    uint8_t sensor_ready_flags = 0U; // 传感器初始化标志位
    bool mpu_ready = false;
    bool cal_loaded;
    AppConfig_t settings;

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
    Lcd_FillColor(0, 0, LCD_WIDTH - 1U, LCD_HEIGHT - 1U, COLOR_BLACK);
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

    (void)BL24C02F_Init();

    /* 加载显示设置 */
    (void)AppConfig_Load();
    AppConfig_Get(&settings);
    Lcd_SetBacklightPercent(settings.brightness);

    /* LVGL 与界面初始化 */
    lv_init();
    lv_port_disp_init();
    ui_init();
    UiNavigation_Init();
    /* 熄屏状态机以此刻为计时起点，并再次按设置应用亮度 */
    AppDisplay_Init();
    cal_loaded = TouchCal_Load();

    /* 首帧刷新前先填一次真实时间：传感器初始化会占用数百毫秒，
     * 否则首页会带着 SquareLine 的占位文本停留到显示任务首次循环 */
    UiHomeView_UpdateTime();

    lv_refr_now(NULL); /* 首页初始化完成后立即刷新，减少上电黑屏时间 */

    /* 输入队列必须先于 LVGL 输入设备注册完成创建，否则 read_cb 读不到触摸 */
    if (!TaskInput_Create())
    {
        Error_Handler();
    }
    lv_port_indev_init();

    /* 未加载到校准参数时进入校准页 */
    if (cal_loaded == false)
    {
        (void)UiTouchCalView_Start();
    }

    /* 初始化温湿度、气压和运动传感器 */
    if (SensorI2C_Init() == SENSOR_OK)
    {
        Sensor_Status_t aht_result;
        Sensor_Status_t spl06_result;
        Sensor_Status_t mpu_result;

        aht_result = AHT_Init();

        if (aht_result == SENSOR_OK)
        {
            sensor_ready_flags |= TASK_SENSOR_AHT_READY;
        }
        else
        {
            AppStatus_Report((uint32_t)APP_STATUS_AHT_INIT_BASE + (uint32_t)aht_result);
        }

        spl06_result = SPL06_Init();

        if (spl06_result == SENSOR_OK)
        {
            sensor_ready_flags |= TASK_SENSOR_BAROMETER_READY;
        }
        else
        {
            AppStatus_Report((uint32_t)APP_STATUS_BARO_INIT_BASE + (uint32_t)spl06_result);
        }

        mpu_result = MPU_DMP_Init();

        if (mpu_result == SENSOR_OK)
        {
            mpu_ready = true;
        }
        else if (aht_result == SENSOR_OK)
        {
            AppStatus_Report((uint32_t)APP_STATUS_MPU_INIT_BASE + (uint32_t)mpu_result);
        }
    }
    else
    {
        AppStatus_Report(APP_STATUS_SENSOR_I2C_INIT);
    }

    if (!TaskDatasave_Create())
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
    (void)TaskMotion_Create(mpu_ready);

    vTaskDelete(NULL);
}

/* ================ 对外接口 ================ */

bool TaskInit_Create(void)
{
    if (xTaskCreate(TaskInit, TASK_INIT_NAME, TASK_INIT_STACK_WORDS, NULL, TASK_INIT_PRIORITY, NULL) != pdPASS)
    {
        return false;
    }

    return true;
}
