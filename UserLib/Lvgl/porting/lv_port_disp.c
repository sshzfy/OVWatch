#include "lv_port_disp.h"

#include "lcd.h"

#include "lvgl/lvgl.h"

#if (LV_COLOR_DEPTH != 16) && (LV_COLOR_DEPTH != 32)
#error "lv_port_disp.c supports LV_COLOR_DEPTH 16 or 32"
#endif

/* A partial buffer keeps RAM usage bounded while avoiding one-row redraws. */
#define LV_PORT_DISP_DRAW_ROWS 10U

static lv_disp_draw_buf_t s_draw_buf;
static lv_color_t s_draw_pixels[LCD_WIDTH * LV_PORT_DISP_DRAW_ROWS];
static __align(4) uint8_t s_lcd_line[LCD_WIDTH * 2U];

static void LvPortDisp_Flush(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p)
{
    int32_t y;
    int32_t x;
    uint32_t width;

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
#if (LV_COLOR_DEPTH == 16)
            uint16_t color = src[x].full;
#else
            uint16_t color = (uint16_t)(((uint16_t)(src[x].ch.red & 0xF8U) << 8) |
                                        ((uint16_t)(src[x].ch.green & 0xFCU) << 3) |
                                        ((uint16_t)(src[x].ch.blue & 0xF8U) >> 3));
#endif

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

void lv_port_disp_init(void)
{
    static lv_disp_drv_t disp_drv;

    lv_disp_draw_buf_init(&s_draw_buf, s_draw_pixels, NULL,
                          LCD_WIDTH * LV_PORT_DISP_DRAW_ROWS);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = LCD_WIDTH;
    disp_drv.ver_res = LCD_HEIGHT;
    disp_drv.flush_cb = LvPortDisp_Flush;
    disp_drv.draw_buf = &s_draw_buf;
    (void)lv_disp_drv_register(&disp_drv);
}
