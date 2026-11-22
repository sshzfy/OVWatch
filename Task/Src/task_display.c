#include "task_display.h"

#include "config.h"
#include "lcd.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "touch.h"
#include "ui.h"

#include "FreeRTOS.h"
#include "task.h"

#if (TASK_DISPLAY_STACK_WORDS < configMINIMAL_STACK_SIZE)
#error "TASK_DISPLAY_STACK_WORDS must be at least configMINIMAL_STACK_SIZE"
#endif

#if (TASK_DISPLAY_PRIORITY >= configMAX_PRIORITIES)
#error "TASK_DISPLAY_PRIORITY must be below configMAX_PRIORITIES"
#endif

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

static void TaskDisplay(void *argument)
{
    TickType_t last_tick;
    TickType_t now_tick;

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

    Lcd_SetBacklightPercent(TASK_DISPLAY_BACKLIGHT_PERCENT);

    /* 初始化主屏幕 */
    lv_init();
    lv_port_disp_init();
    ui_init();

    lv_refr_now(NULL);

    (void)Touch_Init();
    lv_port_indev_init();

    last_tick = xTaskGetTickCount();
    for (;;)
    {
        now_tick = xTaskGetTickCount();
        if (now_tick != last_tick)
        {
            lv_tick_inc((uint32_t)(now_tick - last_tick) * (uint32_t)portTICK_PERIOD_MS);
            last_tick = now_tick;
        }

        vTaskDelay(pdMS_TO_TICKS(TaskDisplay_GetLvglDelay()));
    }
}

bool TaskDisplay_Create(void)
{
    return xTaskCreate(TaskDisplay, TASK_DISPLAY_NAME, TASK_DISPLAY_STACK_WORDS, NULL, TASK_DISPLAY_PRIORITY, NULL) == pdPASS;
}
