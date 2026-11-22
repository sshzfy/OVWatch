#include "task_display.h"

#include "config.h"
#include "lcd.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "task_touch.h"
#include "ui.h"
#include "ui_navigation.h"

#include "FreeRTOS.h"
#include "task.h"

/**
 * @brief 运行一次 LVGL 定时器处理，并限制任务休眠时间。
 * @return uint32_t LVGL 延迟时间，单位毫秒
 */
static uint32_t TaskDisplay_GetLvglDelay(void)
{
    uint32_t delay_ms = lv_timer_handler();

    if (delay_ms < TASK_DISPLAY_LVGL_MIN_DELAY_MS)
    {
        delay_ms = TASK_DISPLAY_LVGL_MIN_DELAY_MS;
    }
    else if (delay_ms > TASK_DISPLAY_LVGL_MAX_DELAY_MS)
    {
        delay_ms = TASK_DISPLAY_LVGL_MAX_DELAY_MS;
    }

    return delay_ms;
}

/** @brief 显示任务，负责初始化显示、处理 LVGL 定时器和滑动手势。 */
static void TaskDisplay(void *argument)
{
    TickType_t last_tick; // 上次更新时间戳
    TickType_t now_tick;  // 当前时间戳
    uint32_t lv_delay_ms; // LVGL 延迟时间
    GestureID_t gesture;  // 手势ID

    (void)argument;

    /* 初始化LCD显示，失败则闪烁屏幕 */
    if (Lcd_Init() != LCD_OK)
    {
        for (;;)
        {
            Lcd_SetBacklightPercent(TASK_DISPLAY_ERROR_BRIGHTNESS);
            vTaskDelay(pdMS_TO_TICKS(TASK_DISPLAY_ERROR_PERIOD_MS));

            Lcd_SetBacklightPercent(0U);
            vTaskDelay(pdMS_TO_TICKS(TASK_DISPLAY_ERROR_PERIOD_MS));
        }
    }

    Lcd_SetBacklightPercent(TASK_DISPLAY_BACKLIGHT_PERCENT); /* 初始化背光亮度 100% */

    /* 初始化 LVGL、显示移植层、首页和页面路由器。 */
    lv_init();
    lv_port_disp_init();
    ui_init();
    UiNavigation_Init();

    /* 首页初始化完成后立即刷新，减少上电黑屏时间。 */
    lv_refr_now(NULL);

    /* 触摸任务已经独立采样，这里只注册 LVGL 输入设备。 */
    lv_port_indev_init();

    last_tick = xTaskGetTickCount();
    for (;;)
    {
        now_tick = xTaskGetTickCount();
        if (now_tick != last_tick)
        {
            lv_tick_inc((uint32_t)(now_tick - last_tick) * (uint32_t)portTICK_PERIOD_MS); /* 更新 LVGL 时间戳增量 */
            last_tick = now_tick;
        }

        lv_delay_ms = TaskDisplay_GetLvglDelay(); // 获取 LVGL 延迟时间

        /* 滑动手势由触摸任务产生，统一交给页面路由器处理。 */
        gesture = TaskTouch_ConsumeGesture();
        if (gesture != NOGESTURE)
        {
            UiNavigation_HandleGesture(gesture);
        }

        vTaskDelay(pdMS_TO_TICKS(lv_delay_ms));
    }
}

/** @brief 创建显示任务；返回 false 表示 FreeRTOS 堆空间不足。 */
bool TaskDisplay_Create(void)
{
    return xTaskCreate(TaskDisplay, TASK_DISPLAY_NAME, TASK_DISPLAY_STACK_WORDS, NULL, TASK_DISPLAY_PRIORITY, NULL) == pdPASS;
}
