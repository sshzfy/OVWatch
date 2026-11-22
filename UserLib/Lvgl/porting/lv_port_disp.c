#include "lv_port_disp.h"

#include "lcd.h"

#include "lvgl/lvgl.h"

#define LV_PORT_DISP_DRAW_ROWS 10U // LVGL 每次至少准备 10 行绘制缓冲

static lv_disp_draw_buf_t s_draw_buf;
static lv_color_t s_draw_pixels[LCD_WIDTH * LV_PORT_DISP_DRAW_ROWS]; // LVGL RGB565 绘制缓冲
static __align(4) uint8_t s_lcd_line[LCD_WIDTH * 2U];                // 一行像素转换后的 SPI 字节缓冲

/** @brief LVGL 刷新回调：将绘制区域逐行转换为高字节在前的 RGB565 数据，
 *         再调用 Lcd_DrawPixels() 写入屏幕。
 */
static void LvPortDisp_Flush(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p)
{
    int32_t y;
    int32_t x;
    uint32_t width;

    /* 非法区域直接结束刷新，避免访问缓冲边界之外。 */
    if ((area->x2 < area->x1) || (area->y2 < area->y1) ||
        (area->x1 < 0) || (area->y1 < 0) ||
        (area->x2 >= (int32_t)LCD_WIDTH) || (area->y2 >= (int32_t)LCD_HEIGHT))
    {
        lv_disp_flush_ready(disp_drv);
        return;
    }

    width = (uint32_t)(area->x2 - area->x1 + 1);

    for (y = area->y1; y <= area->y2; y++)
    {
        const lv_color_t *src = color_p + (uint32_t)(y - area->y1) * width;

        for (x = 0; x < (int32_t)width; x++)
        {
            uint16_t color = src[x].full;

            /* ST7789 按高字节在前接收 RGB565。 */
            s_lcd_line[(uint32_t)x * 2U] = (uint8_t)(color >> 8);
            s_lcd_line[(uint32_t)x * 2U + 1U] = (uint8_t)(color & 0xFFU);
        }

        if (Lcd_DrawPixels((uint16_t)area->x1, (uint16_t)y,
                           (uint16_t)area->x2, (uint16_t)y,
                           s_lcd_line) != LCD_OK)
        {
            break;
        }
    }

    lv_disp_flush_ready(disp_drv);
}

/** @brief 注册 LVGL 显示设备并配置分辨率、刷新回调。 */
void lv_port_disp_init(void)
{
    static lv_disp_drv_t disp_drv;

    lv_disp_draw_buf_init(&s_draw_buf, s_draw_pixels, NULL, LCD_WIDTH * LV_PORT_DISP_DRAW_ROWS);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = LCD_WIDTH;
    disp_drv.ver_res = LCD_HEIGHT;
    disp_drv.flush_cb = LvPortDisp_Flush;
    disp_drv.draw_buf = &s_draw_buf;
    (void)lv_disp_drv_register(&disp_drv);
}
