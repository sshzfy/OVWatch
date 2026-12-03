#include "lv_port_disp.h"

#include "lcd.h"

#include "lvgl/lvgl.h"

#define LV_PORT_DISP_DRAW_ROWS 10U       // 每个 LVGL 绘制缓冲的行数
#define LV_PORT_DISP_DMA_TIMEOUT_MS 100U // 等待上一块 DMA 完成的最长时间

static lv_disp_draw_buf_t s_draw_buf;
static lv_disp_drv_t s_disp_drv;
static __align(4) lv_color_t s_draw_pixels_1[LCD_WIDTH * LV_PORT_DISP_DRAW_ROWS];
static __align(4) lv_color_t s_draw_pixels_2[LCD_WIDTH * LV_PORT_DISP_DRAW_ROWS];

/** @brief DMA 完成后释放 LVGL 绘制缓冲。 */
static void LvPortDisp_FlushComplete(bool success)
{
    (void)success;
    lv_disp_flush_ready(&s_disp_drv);
}

/** @brief 将整个绘制区域转换为 ST7789 SPI 字节序并启动一次 DMA。
 *  @note LVGL 在该区域 flush_ready 前不会复用当前缓冲区。
 */
static void LvPortDisp_Flush(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p)
{
    uint32_t width;
    uint32_t height;
    uint32_t pixel_count;
    uint32_t index;
    uint16_t *pixels;

    if ((disp_drv == NULL) || (area == NULL) || (color_p == NULL) ||
        (area->x2 < area->x1) || (area->y2 < area->y1) ||
        (area->x1 < 0) || (area->y1 < 0) ||
        (area->x2 >= (int32_t)LCD_WIDTH) || (area->y2 >= (int32_t)LCD_HEIGHT))
    {
        if (disp_drv != NULL)
        {
            lv_disp_flush_ready(disp_drv);
        }
        return;
    }

    width = (uint32_t)(area->x2 - area->x1 + 1);
    height = (uint32_t)(area->y2 - area->y1 + 1);
    pixel_count = width * height;
    pixels = (uint16_t *)color_p;

    /* LVGL RGB565 在内存中为低字节在前，ST7789 需要高字节在前。 */
    for (index = 0U; index < pixel_count; index++)
    {
        pixels[index] = (uint16_t)((pixels[index] >> 8) | (pixels[index] << 8));
    }

    /* 双缓冲允许 CPU 绘制下一块，但底层只有一个 DMA 通道。 */
    if ((Lcd_WaitReady(LV_PORT_DISP_DMA_TIMEOUT_MS) == false) ||
        (Lcd_DrawPixelsAsync((uint16_t)area->x1, (uint16_t)area->y1,
                             (uint16_t)area->x2, (uint16_t)area->y2,
                             (const uint8_t *)color_p) != LCD_OK))
    {
        lv_disp_flush_ready(disp_drv);
    }
}

/** @brief 注册 LVGL 显示设备并启用双缓冲。 */
void lv_port_disp_init(void)
{
    lv_disp_draw_buf_init(&s_draw_buf,
                          s_draw_pixels_1,
                          s_draw_pixels_2,
                          LCD_WIDTH * LV_PORT_DISP_DRAW_ROWS);

    Lcd_SetFlushCompleteCallback(LvPortDisp_FlushComplete);

    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res = LCD_WIDTH;
    s_disp_drv.ver_res = LCD_HEIGHT;
    s_disp_drv.flush_cb = LvPortDisp_Flush;
    s_disp_drv.draw_buf = &s_draw_buf;
    (void)lv_disp_drv_register(&s_disp_drv);
}
