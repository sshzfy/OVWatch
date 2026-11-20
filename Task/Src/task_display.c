#include "task_display.h"

#include "config.h"
#include "lcd.h"
#include "touch.h"
#include "main.h"

#include "FreeRTOS.h"
#include "task.h"

#if (TASK_DISPLAY_STACK_WORDS < configMINIMAL_STACK_SIZE)
#error "TASK_DISPLAY_STACK_WORDS must be at least configMINIMAL_STACK_SIZE"
#endif

#if (TASK_DISPLAY_PRIORITY >= configMAX_PRIORITIES)
#error "TASK_DISPLAY_PRIORITY must be below configMAX_PRIORITIES"
#endif

static uint16_t TaskDisplay_GestureColor(GestureID_t gesture)
{
    switch (gesture)
    {
    case CLICK:
        return COLOR_GREEN;

    case UPGLIDE:
        return COLOR_BLUE;

    case DOWNGLIDE:
        return COLOR_RED;

    case LEFTGLIDE:
        return COLOR_YELLOW;

    case RIGHTGLIDE:
        return COLOR_CYAN;

    default:
        return COLOR_BLACK;
    }
}

static void TaskDisplay_DrawTouchMarker(uint16_t x, uint16_t y, uint16_t color)
{
    uint16_t x2;
    uint16_t y2;

    if ((x >= LCD_WIDTH) || (y >= LCD_HEIGHT))
    {
        return;
    }

    x2 = (uint16_t)(x + TASK_DISPLAY_TOUCH_MARKER_SIZE - 1U);
    y2 = (uint16_t)(y + TASK_DISPLAY_TOUCH_MARKER_SIZE - 1U);

    if (x2 >= LCD_WIDTH)
    {
        x2 = LCD_WIDTH - 1U;
    }
    if (y2 >= LCD_HEIGHT)
    {
        y2 = LCD_HEIGHT - 1U;
    }

    (void)Lcd_FillColor(x, y, x2, y2, color);
}

static void TaskDisplay_TouchTest(void)
{
    CST816_Info_t info;
    GestureID_t gesture = NOGESTURE;
    uint16_t last_x = 0U;
    uint16_t last_y = 0U;
    bool marker_valid = false;
    uint8_t touch_result = Touch_Init();

    /* Bottom 20 pixels: green means touch init OK, red means init failed. */
    (void)Lcd_FillColor(0U, LCD_HEIGHT - 20U, LCD_WIDTH - 1U, LCD_HEIGHT - 1U,
                        (touch_result == 0U) ? COLOR_GREEN : COLOR_RED);

    if (touch_result != 0U)
    {
        for (;;)
        {
            HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
            vTaskDelay(pdMS_TO_TICKS(500U));
        }
    }

    for (;;)
    {
        if (Touch_Read(&info) == 0U)
        {
            gesture = Touch_GetGesture();

            if (marker_valid)
            {
                TaskDisplay_DrawTouchMarker(last_x, last_y, COLOR_BLACK);
            }

            if ((info.X_Pos < LCD_WIDTH) && (info.Y_Pos < LCD_HEIGHT))
            {
                TaskDisplay_DrawTouchMarker((uint16_t)info.X_Pos,
                                            (uint16_t)info.Y_Pos,
                                            COLOR_WHITE);
                last_x = (uint16_t)info.X_Pos;
                last_y = (uint16_t)info.Y_Pos;
                marker_valid = true;
            }
            else
            {
                marker_valid = false;
            }

            if (gesture != NOGESTURE)
            {
                (void)Lcd_FillColor(0U, LCD_HEIGHT - 20U,
                                    LCD_WIDTH - 1U, LCD_HEIGHT - 1U,
                                    TaskDisplay_GestureColor(gesture));
            }
        }

        vTaskDelay(pdMS_TO_TICKS(TASK_DISPLAY_TOUCH_PERIOD_MS));
    }
}

static void TaskDisplay(void *argument)
{
    (void)argument;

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

    Lcd_DrawTestPattern();
    TaskDisplay_TouchTest();
}

bool TaskDisplay_Create(void)
{
    return xTaskCreate(TaskDisplay, TASK_DISPLAY_NAME, TASK_DISPLAY_STACK_WORDS, NULL, TASK_DISPLAY_PRIORITY, NULL) == pdPASS;
}
