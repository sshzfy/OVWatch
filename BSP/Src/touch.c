#include "touch.h"

#include "soft_i2c.h"

#include "FreeRTOS.h"
#include "task.h"

static Soft_I2C_t s_touch_i2c =
    {
        .SCL_Port = TOUCH_SCL_GPIO_Port,
        .SDA_Port = TOUCH_SDA_GPIO_Port,
        .SCL_Pin = TOUCH_SCL_Pin,
        .SDA_Pin = TOUCH_SDA_Pin,
};

volatile bool g_touch_ready = false;        // 触摸屏是否初始化完成
static uint8_t s_finger_num = 0U;           // 当前触摸屏手指数量
volatile GestureID_t g_gesture = NOGESTURE; // 检测到的触摸屏手势

/** @brief 读取触摸屏寄存器数据
 *  @param reg 寄存器地址
 *  @param data 存储读取数据的缓冲区
 *  @param length 要读取的字节数
 *  @return uint8_t 0:成功 1:失败
 */
static uint8_t Touch_ReadBytes(uint8_t reg, uint8_t *data, uint8_t length)
{
    if ((data == NULL) || (length == 0U))
    {
        return 1U;
    }

    return Soft_I2C_Receive_Bytes(&s_touch_i2c, Device_Addr, reg, data, length);
}

/** @brief 写入触摸屏寄存器数据
 *  @param reg 寄存器地址
 *  @param data 要写入的数据
 *  @param length 要写入的字节数
 *  @return uint8_t 0:成功 1:失败
 */
static uint8_t Touch_WriteBytes(uint8_t reg, uint8_t *data, uint8_t length)
{
    if ((data == NULL) || (length == 0U))
    {
        return 1U;
    }

    return Soft_I2C_Send_Bytes(&s_touch_i2c, Device_Addr, reg, data, length);
}

/** @brief 通过 RST 引脚执行一次硬复位，等待控制器内部启动。 */
void Touch_Reset(void)
{
    HAL_GPIO_WritePin(TOUCH_RST_GPIO_Port, TOUCH_RST_Pin, GPIO_PIN_RESET);
    vTaskDelay(pdMS_TO_TICKS(10U));
    HAL_GPIO_WritePin(TOUCH_RST_GPIO_Port, TOUCH_RST_Pin, GPIO_PIN_SET);
    vTaskDelay(pdMS_TO_TICKS(100U));
}

/** @brief 读取触摸屏寄存器数据
 *  @param reg 寄存器地址
 *  @return uint8_t 寄存器值
 */
uint8_t Touch_ReadRegister(uint8_t reg)
{
    uint8_t value = 0U;

    if (Touch_ReadBytes(reg, &value, 1U) != 0U)
    {
        return 0U;
    }

    return value;
}

/** @brief 写入触摸屏寄存器数据
 *  @param reg 寄存器地址
 *  @param data 要写入的数据
 *  @return uint8_t 0:成功 1:失败
 */
uint8_t Touch_WriteRegister(uint8_t reg, uint8_t data)
{
    return Touch_WriteBytes(reg, &data, 1U);
}

/** @brief 获取触摸屏芯片ID
 *  @return uint8_t 芯片ID
 */
uint8_t Touch_GetChipID(void)
{
    return Touch_ReadRegister(ChipID);
}

/** @brief 初始化触摸屏控制器：
 *         配置 GPIO/软件 I2C、复位、校验芯片 ID
 *         设置手势掩模式、关闭自动睡眠模式。
 *  @return uint8_t 0:成功 1:失败
 */
uint8_t Touch_Init(void)
{
    uint8_t chip_id = 0U;
    uint8_t motion_mask = (uint8_t)M_DISABLE;
    uint8_t disp_auto_sleep = 1U; // 关闭自动睡眠模式

    g_touch_ready = false;
    g_gesture = NOGESTURE;
    s_finger_num = 0U;

    Soft_I2C_Init(&s_touch_i2c);
    Touch_Reset();

    /* 允许 CST816S/T/D 三种兼容芯片。 */
    chip_id = Touch_GetChipID();
    if ((chip_id != CST816S) &&
        (chip_id != CST816T) &&
        (chip_id != CST816D))
    {
        return 1U;
    }

    /* 只保留单击和普通滑动手势，关闭双击及连续动作。 */
    if (Touch_WriteBytes(MotionMask, &motion_mask, 1U) != 0U)
    {
        return 2U;
    }

    /* 关闭自动睡眠模式 */
    if (Touch_WriteBytes(DisAutoSleep, &disp_auto_sleep, 1U) != 0U)
    {
        return 3U;
    }

    g_touch_ready = true;

    return 0U;
}

/** @brief 连续读取 6 个寄存器数据：手势ID、手指数、X/Y 坐标。
 *  @param info 存储读取到的触摸屏信息的结构体指针。
 *  @return uint8_t 0:成功 1:失败
 */
uint8_t Touch_Read(CST816_Info_t *info)
{
    uint8_t buffer[6] = {0};
    uint8_t gesture_raw;

    if (info == NULL)
    {
        return 1U;
    }
    if (g_touch_ready == false)
    {
        return 2U;
    }

    /* 读取触摸屏寄存器数据 */
    if (Touch_ReadBytes(GestureID, buffer, sizeof(buffer)) != 0U)
    {
        return 3U;
    }

    /* 解析手势ID */
    gesture_raw = buffer[0];
    switch (gesture_raw)
    {
    case 0x01U:
        g_gesture = DOWNGLIDE;
        break;
    case 0x02U:
        g_gesture = UPGLIDE;
        break;
    case 0x03U:
        g_gesture = LEFTGLIDE;
        break;
    case 0x04U:
        g_gesture = RIGHTGLIDE;
        break;
    case 0x05U:
        g_gesture = CLICK;
        break;
    default:
        g_gesture = NOGESTURE;
        break;
    }

    s_finger_num = buffer[1];

    /* 点击位置 */
    info->X_Pos = (unsigned int)(((uint16_t)(buffer[2] & 0x0FU) << 8) | buffer[3]);
    info->Y_Pos = (unsigned int)(((uint16_t)(buffer[4] & 0x0FU) << 8) | buffer[5]);

    return 0U;
}

/** @brief 返回最近一次解析出的手势。 */
GestureID_t Touch_GetGesture(void)
{
    return g_gesture;
}

/** @brief 返回最近一次采样得到的手指数量。 */
uint8_t Touch_GetFingerNum(void)
{
    return s_finger_num;
}

/** @brief 进入触摸屏睡眠模式 */
uint8_t Touch_Sleep(void)
{
    uint8_t sleep_mode = 0x03U;

    if (g_touch_ready == false)
    {
        return 1U;
    }

    if (Touch_WriteBytes(SleepMode, &sleep_mode, 1U) != 0U)
    {
        return 2U;
    }

    g_touch_ready = false;

    return 0U;
}

/** @brief 从触摸屏睡眠模式唤醒。 */
uint8_t Touch_Wakeup(void)
{
    return Touch_Init();
}
