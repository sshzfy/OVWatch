#include "lcd.h"

#include "gpio.h"
#include "spi.h"
#include "tim.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

/** @brief 验证绘制窗口是否在 LCD 屏幕范围内 */
static inline bool Lcd_RangeIsValid(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    return (x1 <= x2) && (y1 <= y2) &&
           (x2 < LCD_PANEL_WIDTH) && (y2 < LCD_PANEL_HEIGHT);
}

/** @brief 设置绘制窗口 */
static inline bool Lcd_SetWindow(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, LcdWindow_t *window)
{
    if ((window == 0) || !Lcd_RangeIsValid(x1, y1, x2, y2))
    {
        return false;
    }

    window->x1 = x1;
    window->y1 = (uint16_t)(y1 + LCD_PANEL_OFFSET_Y);
    window->x2 = x2;
    window->y2 = (uint16_t)(y2 + LCD_PANEL_OFFSET_Y);
    return true;
}

/** @brief 颜色数据打包为 MSB 格式 */
static inline void Lcd_ColorPackSpi(uint16_t color, uint8_t bytes[2])
{
    bytes[0] = (uint8_t)(color >> 8);    // 高字节
    bytes[1] = (uint8_t)(color & 0xFFU); // 低字节
}

#define LCD_CS_LOW() \
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET) // 选中 LCD
#define LCD_CS_HIGH() \
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET) // 取消选中 LCD
#define LCD_DC_LOW() \
    HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_RESET) // 发送命令
#define LCD_DC_HIGH() \
    HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_SET) // 发送数据
#define LCD_RST_LOW() \
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_RESET) // LCD 重置
#define LCD_RST_HIGH() \
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_SET) // 取消 LCD 重置

#define LCD_SPI_TIMEOUT_MS 1000U        // SPI 超时时间，单位：毫秒
#define LCD_SPI_IDLE_WAIT_LOOPS 100000U // 等待 SPI 闲状态的循环次数
#define LCD_DMA_MAX_BYTES 65535U        // DMA 最大传输字节数

static __align(4) uint8_t s_line_buffer[LCD_WIDTH * 2U];       // LCD 行缓冲区，用于存储要发送的数据
static volatile bool s_dma_busy = false;                       // DMA 是否正在传输数据
static Lcd_FlushCompleteCallback_t s_flush_complete_cb = NULL; // DMA 传输完成回调函数指针
static SemaphoreHandle_t s_lcd_mutex = NULL;                   // LCD 总线事务锁
static SemaphoreHandle_t s_dma_done_sem = NULL;                // DMA 完成通知
static uint8_t s_backlight_on_percent = 100U;                  // LCD 背光亮度百分比

/** @brief 创建 LCD 事务锁和 DMA 完成通知 */
static uint8_t Lcd_CreateSyncObjects(void)
{
    if (s_lcd_mutex == NULL)
    {
        s_lcd_mutex = xSemaphoreCreateMutex();
    }
    if (s_dma_done_sem == NULL)
    {
        s_dma_done_sem = xSemaphoreCreateBinary();
    }

    return ((s_lcd_mutex != NULL) && (s_dma_done_sem != NULL)) ? 1U : 0U;
}

static uint8_t Lcd_Lock(void)
{
    if (s_lcd_mutex == NULL)
    {
        return 0U;
    }

    return (xSemaphoreTake(s_lcd_mutex, portMAX_DELAY) == pdTRUE) ? 1U : 0U;
}

static void Lcd_Unlock(void)
{
    if (s_lcd_mutex != NULL)
    {
        (void)xSemaphoreGive(s_lcd_mutex);
    }
}

/** @brief 等待上一次异步 DMA 完成
 *  @param timeout_ms 最长等待时间，单位毫秒
 *  @return true 表示总线已空闲，false 表示等待超时或同步对象不可用
 */
bool Lcd_WaitReady(uint32_t timeout_ms)
{
    if (!s_dma_busy)
    {
        return true;
    }
    if (s_dma_done_sem == NULL)
    {
        return false;
    }

    return xSemaphoreTake(s_dma_done_sem, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

/** @brief 清除可能残留的 DMA 完成通知 */
static void Lcd_DrainDmaDone(void)
{
    if (s_dma_done_sem != NULL)
    {
        while (xSemaphoreTake(s_dma_done_sem, 0U) == pdTRUE)
        {
        }
    }
}

/** @brief 通过 SPI 发送数据
 *  @param data 要发送的数据指针
 *  @param length 要发送的数据长度
 *  @return true 发送成功，false 发送失败
 */
static bool Lcd_SpiSend(const uint8_t *data, uint16_t length)
{
    if ((data == 0) || (length == 0U))
    {
        return true;
    }

    return HAL_SPI_Transmit(&hspi1, (uint8_t *)data, length, LCD_SPI_TIMEOUT_MS) == HAL_OK;
}

/** @brief 通过 SPI 发送命令和数据
 *  @param command 要发送的命令
 *  @param data 要发送的数据指针
 *  @param length 要发送的数据长度
 *  @return true 发送成功，false 发送失败
 */
static bool Lcd_WriteCmdData(uint8_t command, const uint8_t *data, uint16_t length)
{
    bool ret;

    LCD_CS_LOW();
    LCD_DC_LOW();
    ret = Lcd_SpiSend(&command, 1U);
    if (ret && (length > 0U))
    {
        LCD_DC_HIGH();
        ret = Lcd_SpiSend(data, length);
    }
    LCD_CS_HIGH();
    return ret;
}

/** @brief 开始一次像素传输：保持 CS 为低，写入地址窗口并进入写显存模式
 *  @param x1 起始 X 坐标，y1 起始 Y 坐标
 *  @param x2 结束 X 坐标，y2 结束 Y 坐标
 *  @return true 准备成功，false 参数错误或发送失败
 */
static bool Lcd_BeginPixelTransfer(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    LcdWindow_t window;
    uint8_t address[4];
    uint8_t command;

    if (!Lcd_SetWindow(x1, y1, x2, y2, &window))
    {
        return false;
    }

    LCD_CS_LOW();

    command = 0x2AU; // 列窗口
    address[0] = (uint8_t)(window.x1 >> 8);
    address[1] = (uint8_t)(window.x1 & 0xFFU);
    address[2] = (uint8_t)(window.x2 >> 8);
    address[3] = (uint8_t)(window.x2 & 0xFFU);
    LCD_DC_LOW();
    if (!Lcd_SpiSend(&command, 1U))
    {
        goto error;
    }
    LCD_DC_HIGH();
    if (!Lcd_SpiSend(address, sizeof(address)))
    {
        goto error;
    }

    command = 0x2BU; // 行窗口
    address[0] = (uint8_t)(window.y1 >> 8);
    address[1] = (uint8_t)(window.y1 & 0xFFU);
    address[2] = (uint8_t)(window.y2 >> 8);
    address[3] = (uint8_t)(window.y2 & 0xFFU);
    LCD_DC_LOW();
    if (!Lcd_SpiSend(&command, 1U))
    {
        goto error;
    }
    LCD_DC_HIGH();
    if (!Lcd_SpiSend(address, sizeof(address)))
    {
        goto error;
    }

    command = 0x2CU; // 写显存
    LCD_DC_LOW();
    if (!Lcd_SpiSend(&command, 1U))
    {
        goto error;
    }
    LCD_DC_HIGH();
    return true;

error:
    LCD_CS_HIGH();
    return false;
}

/** @brief 等待 SPI 闲状态，最多等待 LCD_SPI_IDLE_WAIT_LOOPS 次 */
static void Lcd_WaitSpiIdle(void)
{
    uint32_t wait = LCD_SPI_IDLE_WAIT_LOOPS;

    while (((hspi1.Instance->SR & SPI_FLAG_BSY) != 0U) && (wait > 0U))
    {
        wait--;
    }
}

/** @brief 完成像素传输，保持 CS 为高，写入结束命令
 *  @param ok 是否传输成功
 *  @return LCD_OK 成功，LCD_ERR_TIMEOUT 失败
 */
static Lcd_Status_t Lcd_EndPixelTransfer(bool ok)
{
    LCD_CS_HIGH();
    return ok ? LCD_OK : LCD_ERR_TIMEOUT;
}

/** @brief 延时指定毫秒数
 *  @param delay_ms 延时时间，单位毫毫秒
 */
static void Lcd_DelayMs(uint32_t delay_ms)
{
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
}

/**
 * @brief 初始化 LCD
 * @return LCD_OK 成功，LCD_ERR_TIMEOUT 失败
 */
Lcd_Status_t Lcd_Init(void)
{
    static const uint8_t b2[] = {0x0CU, 0x0CU, 0x00U, 0x33U, 0x33U};
    static const uint8_t d0[] = {0xA4U, 0xA1U};
    static const uint8_t gamma_pos[] = {
        0xD0U, 0x04U, 0x0DU, 0x11U, 0x13U, 0x2BU, 0x3FU,
        0x54U, 0x4CU, 0x18U, 0x0DU, 0x0BU, 0x1FU, 0x23U};
    static const uint8_t gamma_neg[] = {
        0xD0U, 0x04U, 0x0CU, 0x11U, 0x13U, 0x2CU, 0x3FU,
        0x44U, 0x51U, 0x2FU, 0x1FU, 0x1FU, 0x20U, 0x23U};

    if (Lcd_CreateSyncObjects() == 0U)
    {
        return LCD_ERR_MUTEX;
    }

    if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3) != HAL_OK)
    {
        return LCD_ERR_TIMEOUT;
    }

    Lcd_SetBacklightPercent(100U);
    LCD_CS_HIGH();
    LCD_DC_HIGH();

    LCD_RST_LOW();
    Lcd_DelayMs(100U);
    LCD_RST_HIGH();
    Lcd_DelayMs(120U);

    /* 退出 sleep 模式 */
    if (!Lcd_WriteCmdData(0x11U, NULL, 0U))
    {
        return LCD_ERR_TIMEOUT;
    }
    Lcd_DelayMs(120U); // 等待显示使能

    if (!Lcd_WriteCmdData(0x36U, (const uint8_t[]){0x00U}, 1U) ||
        !Lcd_WriteCmdData(0x3AU, (const uint8_t[]){0x05U}, 1U) ||
        !Lcd_WriteCmdData(0xB2U, b2, sizeof(b2)) ||
        !Lcd_WriteCmdData(0xB7U, (const uint8_t[]){0x35U}, 1U) ||
        !Lcd_WriteCmdData(0xBBU, (const uint8_t[]){0x19U}, 1U) ||
        !Lcd_WriteCmdData(0xC0U, (const uint8_t[]){0x2CU}, 1U) ||
        !Lcd_WriteCmdData(0xC2U, (const uint8_t[]){0x01U}, 1U) ||
        !Lcd_WriteCmdData(0xC3U, (const uint8_t[]){0x12U}, 1U) ||
        !Lcd_WriteCmdData(0xC4U, (const uint8_t[]){0x20U}, 1U) ||
        !Lcd_WriteCmdData(0xC6U, (const uint8_t[]){0x0FU}, 1U) ||
        !Lcd_WriteCmdData(0xD0U, d0, sizeof(d0)) ||
        !Lcd_WriteCmdData(0xE0U, gamma_pos, sizeof(gamma_pos)) ||
        !Lcd_WriteCmdData(0xE1U, gamma_neg, sizeof(gamma_neg)) ||
        !Lcd_WriteCmdData(0x21U, NULL, 0U) ||
        !Lcd_WriteCmdData(0x29U, NULL, 0U))
    {
        return LCD_ERR_TIMEOUT;
    }

    Lcd_DelayMs(20U);

    if (Lcd_FillColor(0U, 0U, LCD_WIDTH - 1U, LCD_HEIGHT - 1U,
                      COLOR_BLACK) != LCD_OK)
    {
        return LCD_ERR_TIMEOUT;
    }

    Lcd_SetBacklightPercent(10U);

    return LCD_OK;
}

/** @brief 控制 LCD 显示电源
 *  @param on 是否开启电源
 */
void Lcd_DisplayPower(bool on)
{
    if (Lcd_Lock() == 0U)
    {
        return;
    }
    if (!Lcd_WaitReady(LCD_SPI_TIMEOUT_MS))
    {
        Lcd_Unlock();
        return;
    }

    if (on)
    {
        (void)Lcd_WriteCmdData(0x29U, NULL, 0U);
        Lcd_SetBacklightPercent(s_backlight_on_percent);
    }
    else
    {
        Lcd_SetBacklightPercent(0U);
        (void)Lcd_WriteCmdData(0x28U, NULL, 0U);
    }

    Lcd_Unlock();
}

/** @brief 填充指定区域为指定颜色
 *  @param x1 要填充的起始 x 坐标，y1 要填充的起始 y 坐标
 *         x2 要填充的结束 x 坐标，y2 要填充的结束 y 坐标
 *  @param color 要填充的颜色
 *  @return LCD_OK 成功，LCD_ERR_PARAM 参数错误
 */
Lcd_Status_t Lcd_FillColor(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color)
{
    uint16_t width;
    uint16_t height;
    uint16_t idx;
    uint8_t color_bytes[2];
    Lcd_Status_t ret = LCD_OK;

    if (!Lcd_RangeIsValid(x1, y1, x2, y2))
    {
        return LCD_ERR_PARAM;
    }
    if (Lcd_Lock() == 0U)
    {
        return LCD_ERR_MUTEX;
    }
    if (!Lcd_WaitReady(LCD_SPI_TIMEOUT_MS))
    {
        Lcd_Unlock();
        return LCD_ERR_TIMEOUT;
    }

    width = (uint16_t)(x2 - x1 + 1U);
    height = (uint16_t)(y2 - y1 + 1U);
    Lcd_ColorPackSpi(color, color_bytes);

    /* 填充 DMA 缓冲区 */
    for (idx = 0U; idx < width; idx++)
    {
        s_line_buffer[idx * 2U] = color_bytes[0];
        s_line_buffer[idx * 2U + 1U] = color_bytes[1];
    }

    if (!Lcd_BeginPixelTransfer(x1, y1, x2, y2))
    {
        ret = LCD_ERR_PARAM;
        goto exit;
    }

    for (idx = 0U; idx < height; idx++)
    {
        if (!Lcd_SpiSend(s_line_buffer, (uint16_t)(width * 2U)))
        {
            ret = Lcd_EndPixelTransfer(false);
            goto exit;
        }
    }

    ret = Lcd_EndPixelTransfer(true);

exit:
    Lcd_Unlock();
    return ret;
}

/** @brief 绘制指定区域的像素
 *  @param x1 要绘制的起始 x 坐标，y1 要绘制的起始 y 坐标
 *         x2 要绘制的结束 x 坐标，y2 要绘制的结束 y 坐标
 *  @param pixels 要绘制的像素数据，每个像素 2 字节，高字节为红色，低字节为绿色
 *  @return LCD_OK 成功，LCD_ERR_PARAM 参数错误
 */
Lcd_Status_t Lcd_DrawPixels(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, const uint8_t *pixels)
{
    uint32_t remaining;
    uint32_t offset = 0U;
    Lcd_Status_t ret = LCD_OK;

    if ((pixels == NULL) || !Lcd_RangeIsValid(x1, y1, x2, y2))
    {
        return LCD_ERR_PARAM;
    }
    if (Lcd_Lock() == 0U)
    {
        return LCD_ERR_MUTEX;
    }
    if (!Lcd_WaitReady(LCD_SPI_TIMEOUT_MS))
    {
        Lcd_Unlock();
        return LCD_ERR_TIMEOUT;
    }

    if (!Lcd_BeginPixelTransfer(x1, y1, x2, y2))
    {
        ret = LCD_ERR_PARAM;
        goto exit;
    }

    remaining = ((uint32_t)(x2 - x1 + 1U) * (uint32_t)(y2 - y1 + 1U) * 2U);

    while (remaining > 0U)
    {
        uint32_t chunk = (remaining > LCD_DMA_MAX_BYTES) ? LCD_DMA_MAX_BYTES : remaining;

        if (!Lcd_SpiSend(pixels + offset, (uint16_t)chunk))
        {
            ret = Lcd_EndPixelTransfer(false);
            goto exit;
        }

        offset += chunk;
        remaining -= chunk;
    }

    ret = Lcd_EndPixelTransfer(true);

exit:
    Lcd_Unlock();
    return ret;
}

/** @brief 异步绘制指定区域的像素
 *  @param x1 要绘制的起始 x 坐标，y1 要绘制的起始 y 坐标
 *         x2 要绘制的结束 x 坐标，y2 要绘制的结束 y 坐标
 *  @param pixels 要绘制的像素数据，每个像素 2 字节，高字节为红色，低字节为绿色
 *  @return LCD_OK 成功，LCD_ERR_PARAM 参数错误
 *  @return LCD_ERR_BUSY DMA 正在传输，LCD_ERR_DMA DMA 传输错误
 */
Lcd_Status_t Lcd_DrawPixelsAsync(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, const uint8_t *pixels)
{
    uint32_t byte_count;
    Lcd_Status_t ret = LCD_OK;

    if ((pixels == NULL) || !Lcd_RangeIsValid(x1, y1, x2, y2))
    {
        return LCD_ERR_PARAM;
    }
    if (Lcd_Lock() == 0U)
    {
        return LCD_ERR_MUTEX;
    }
    if (s_dma_busy)
    {
        ret = LCD_ERR_BUSY;
        goto exit;
    }

    byte_count = ((uint32_t)(x2 - x1 + 1U) * (uint32_t)(y2 - y1 + 1U) * 2U);
    if (byte_count > LCD_DMA_MAX_BYTES)
    {
        ret = LCD_ERR_PARAM;
        goto exit;
    }
    if (!Lcd_BeginPixelTransfer(x1, y1, x2, y2))
    {
        ret = LCD_ERR_PARAM;
        goto exit;
    }

    Lcd_DrainDmaDone();
    s_dma_busy = true;
    if (HAL_SPI_Transmit_DMA(&hspi1, (uint8_t *)pixels, (uint16_t)byte_count) != HAL_OK)
    {
        s_dma_busy = false;
        LCD_CS_HIGH();
        ret = LCD_ERR_DMA;
        goto exit;
    }

exit:
    Lcd_Unlock();
    return ret;
}

/** @brief 检查 LCD 是否正在传输数据 */
bool Lcd_IsBusy(void)
{
    return s_dma_busy;
}

/** @brief 设置 LCD 刷新完成回调函数 */
void Lcd_SetFlushCompleteCallback(Lcd_FlushCompleteCallback_t callback)
{
    s_flush_complete_cb = callback;
}

/** @brief 设置 LCD 背光亮度
 *  @param percent 背光亮度百分比，范围 0-100
 */
void Lcd_SetBacklightPercent(uint8_t percent)
{
    uint32_t compare;

    if (percent > 100U)
    {
        percent = 100U;
    }

    if (percent > 0U)
    {
        s_backlight_on_percent = percent;
    }
    compare = ((uint32_t)percent * (__HAL_TIM_GET_AUTORELOAD(&htim3) + 1U)) / 100U;
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, compare);
}

/** @brief 在 DMA 中断中结束一次 LCD 事务
 *  @param success true 表示 DMA 传输成功，false 表示 DMA 传输失败
 */
static void Lcd_CompleteDmaFromIsr(bool success)
{
    BaseType_t higher_priority_task_woken = pdFALSE;

    if (success)
    {
        Lcd_WaitSpiIdle();
    }
    LCD_CS_HIGH();
    s_dma_busy = false;

    if (s_dma_done_sem != NULL)
    {
        (void)xSemaphoreGiveFromISR(s_dma_done_sem, &higher_priority_task_woken);
    }
    if (s_flush_complete_cb != NULL)
    {
        s_flush_complete_cb(success);
    }

    portYIELD_FROM_ISR(higher_priority_task_woken);
}

/** @brief SPI 传输完成回调函数 */
void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
    if ((hspi->Instance != SPI1) || !s_dma_busy)
    {
        return;
    }

    Lcd_CompleteDmaFromIsr(true);
}

/** @brief SPI 错误回调函数 */
void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)
{
    if ((hspi->Instance != SPI1) || !s_dma_busy)
    {
        return;
    }

    Lcd_CompleteDmaFromIsr(false);
}
