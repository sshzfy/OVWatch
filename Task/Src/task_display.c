#include "task_display.h"

#include "config.h"
#include "debug.h"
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
    TickType_t last_tick_count;
    TickType_t current_tick_count;
    uint32_t lvgl_delay_ms;
    GestureID_t gesture_id;

    (void)argument;

    /* 冷启动时给屏幕供电和背光留少量上电稳定时间。
     * 注意：本板 PC13 未连接任何器件（原理图 U1 第 2 脚空接），不能用它做启动指示。 */
    vTaskDelay(pdMS_TO_TICKS(TASK_DISPLAY_POWER_SETTLE_MS));

    DBG_PRINTF("[disp] lcd init\r\n");
    /* 初始化LCD显示，失败则闪烁屏幕 */
    if (Lcd_Init() != LCD_OK)
    {
        DBG_PRINTF("[disp] lcd init FAILED\r\n");
        for (;;)
        {
            Lcd_SetBacklightPercent(TASK_DISPLAY_ERROR_BRIGHTNESS);
            vTaskDelay(pdMS_TO_TICKS(TASK_DISPLAY_ERROR_PERIOD_MS));

            Lcd_SetBacklightPercent(0U);
            vTaskDelay(pdMS_TO_TICKS(TASK_DISPLAY_ERROR_PERIOD_MS));
        }
    }

    Lcd_SetBacklightPercent(TASK_DISPLAY_BACKLIGHT_PERCENT); /* 初始化背光亮度 100% */
    DBG_PRINTF("[disp] lcd ok\r\n");

    /* 初始化 LVGL、显示移植层、首页和页面路由器 */
    lv_init();
    lv_port_disp_init();
    ui_init();
    UiNavigation_Init();
    /* 首页初始化完成后立即刷新，减少上电黑屏时间 */
    lv_refr_now(NULL);
    /* 只注册 LVGL 输入设备 */
    lv_port_indev_init();
    DBG_PRINTF("[disp] ui ready\r\n");

    last_tick_count = xTaskGetTickCount();

    /* 主循环 */
    for (;;)
    {
        current_tick_count = xTaskGetTickCount();
        if (current_tick_count != last_tick_count)
        {
            lv_tick_inc((uint32_t)(current_tick_count - last_tick_count) * (uint32_t)portTICK_PERIOD_MS); /* 更新 LVGL 时间戳增量 */
            last_tick_count = current_tick_count;
        }

        /*
         * 先消费硬件手势，再运行 lv_timer_handler()。
         * 只有会触发页面切换的手势才取消当前按压；
         * Setting 页的上下滑动交给 LVGL 原生滚动处理。
         */
        gesture_id = TaskTouch_ConsumeGesture();
        if (gesture_id != NOGESTURE)
        {
            if (UiNavigation_GestureChangesPage(gesture_id) == true)
            {
                lv_port_indev_cancel_press();
            }

            UiNavigation_HandleGesture(gesture_id); /* 处理手势，更新导航状态 */
        }

        lvgl_delay_ms = TaskDisplay_GetLvglDelay(); // 获取 LVGL 延迟时间

        vTaskDelay(pdMS_TO_TICKS(lvgl_delay_ms));
    }
}

/** @brief 创建显示任务；返回 false 表示 FreeRTOS 堆空间不足。 */
bool TaskDisplay_Create(void)
{
    return xTaskCreate(TaskDisplay, TASK_DISPLAY_NAME, TASK_DISPLAY_STACK_WORDS, NULL, TASK_DISPLAY_PRIORITY, NULL) == pdPASS;
}
