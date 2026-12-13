#ifndef __LCD_H__
#define __LCD_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#define LCD_WIDTH           240U // LCD 屏幕宽度
#define LCD_HEIGHT          280U // LCD 屏幕高度
#define LCD_OFFSET_Y        20U  // LCD 屏幕垂直偏移量

#define COLOR(r, g, b) ((uint16_t)((((uint16_t)(r) & 0xF8U) << 8) | \
                                   (((uint16_t)(g) & 0xFCU) << 3) | \
                                   (((uint16_t)(b) & 0xF8U) >> 3)))

#define COLOR_BLACK COLOR(0, 0, 0) // 纯黑，用于初始化清屏

    /*  ================ LCD 窗口结构体 ================ */
    typedef struct
    {
        uint16_t x1;
        uint16_t y1;
        uint16_t x2;
        uint16_t y2;
    } LcdWindow_t;

    /*  ================ LCD 状态枚举 ================ */
    typedef enum
    {
        LCD_OK = 0,      // 成功
        LCD_ERR_PARAM,   // 参数错误
        LCD_ERR_BUSY,    // 繁忙错误
        LCD_ERR_TIMEOUT, // 超时错误
        LCD_ERR_DMA,     // DMA错误
        LCD_ERR_MUTEX    // LCD事务锁不可用
    } Lcd_Status_t;

    typedef void (*Lcd_FlushCompleteCallback_t)(bool success); // LCD 事务完成回调函数

    Lcd_Status_t Lcd_Init(void);
    void Lcd_DisplayPower(bool on);
    bool Lcd_WaitReady(uint32_t timeout_ms);
    Lcd_Status_t Lcd_FillColor(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color);
    Lcd_Status_t Lcd_DrawPixelsAsync(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, const uint8_t *pixels);
    void Lcd_SetFlushCompleteCallback(Lcd_FlushCompleteCallback_t callback);
    void Lcd_SetBacklightPercent(uint8_t percent);

#ifdef __cplusplus
}
#endif

#endif /* __LCD_H__ */
