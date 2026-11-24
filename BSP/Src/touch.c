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
static uint8_t s_finger_count = 0U;         // 当前触摸屏手指数量
volatile GestureID_t g_gesture = NOGESTURE; // 检测到的触摸屏手势

static bool s_gesture_armed = true;      // 是否允许发布新的滑动手势
static bool s_release_seen = false;      // 是否已经检测到松手

/** @brief 判断是否为滑动手势 */
static bool Touch_GestureIsSwipe(GestureID_t gesture_id)
{
    return (gesture_id == UPGLIDE) || (gesture_id == DOWNGLIDE) ||
           (gesture_id == LEFTGLIDE) || (gesture_id == RIGHTGLIDE);
}

/** @brief 判断是否按下 */
static bool Touch_IsPressed(uint8_t finger_count)
{
    return (finger_count != 0U) && (finger_count != 0xFFU);
}

/** @brief 过滤滑动手势，同一次接触期间只发布一次。
 *  @param raw_gesture_id 原始手势ID
 *  @param finger_count 当前触摸屏手指数量
 *  @return GestureID_t 过滤后的手势ID
 */
static GestureID_t Touch_FilterGesture(GestureID_t raw_gesture_id, uint8_t finger_count)
{
    bool is_pressed = Touch_IsPressed(finger_count);

    if (is_pressed == false)
    {
        s_release_seen = true;
    }

    /* 未发布新的滑动手势，才允许下一次物理滑动触发。 */
    if ((s_gesture_armed == false) &&
        (s_release_seen == true) &&
        (raw_gesture_id == NOGESTURE))
    {
        s_gesture_armed = true;      // 允许发布新的滑动手势
        s_release_seen = false;      // 重置松手标志
    }

    /* 滑动手势触发后，禁止发布新的滑动手势，直到松手后 GestureID 回到 0。 */
    if ((s_gesture_armed == true) && Touch_GestureIsSwipe(raw_gesture_id))
    {
        s_gesture_armed = false;                  // 禁止发布新的滑动手势
        s_release_seen = (is_pressed == false);   // 记录本次手势是否已在松手后读取
        return raw_gesture_id;
    }

    return NOGESTURE;
}

static uint8_t Touch_ReadBytes(uint8_t register_address, uint8_t *data_buffer, uint8_t data_length)
{
    if ((data_buffer == NULL) || (data_length == 0U))
    {
        return 1U;
    }

    return Soft_I2C_Receive_Bytes(&s_touch_i2c, Device_Addr, register_address, data_buffer, data_length);
}

static uint8_t Touch_WriteBytes(uint8_t register_address, uint8_t *data_buffer, uint8_t data_length)
{
    if ((data_buffer == NULL) || (data_length == 0U))
    {
        return 1U;
    }

    return Soft_I2C_Send_Bytes(&s_touch_i2c, Device_Addr, register_address, data_buffer, data_length);
}

void Touch_Reset(void)
{
    HAL_GPIO_WritePin(TOUCH_RST_GPIO_Port, TOUCH_RST_Pin, GPIO_PIN_RESET);
    vTaskDelay(pdMS_TO_TICKS(10U));
    HAL_GPIO_WritePin(TOUCH_RST_GPIO_Port, TOUCH_RST_Pin, GPIO_PIN_SET);
    vTaskDelay(pdMS_TO_TICKS(100U));
}

uint8_t Touch_ReadRegister(uint8_t register_address)
{
    uint8_t register_value = 0U;

    if (Touch_ReadBytes(register_address, &register_value, 1U) != 0U)
    {
        return 0U;
    }

    return register_value;
}

uint8_t Touch_WriteRegister(uint8_t register_address, uint8_t register_value)
{
    return Touch_WriteBytes(register_address, &register_value, 1U);
}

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
    uint8_t motion_mask_value = (uint8_t)M_DISABLE;
    uint8_t disable_auto_sleep = 1U; // 关闭自动睡眠模式

    g_touch_ready = false;
    g_gesture = NOGESTURE;
    s_finger_count = 0U;
    s_gesture_armed = true;
    s_release_seen = false;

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
    if (Touch_WriteBytes(MotionMask, &motion_mask_value, 1U) != 0U)
    {
        return 2U;
    }

    /* 关闭自动睡眠模式 */
    if (Touch_WriteBytes(DisAutoSleep, &disable_auto_sleep, 1U) != 0U)
    {
        return 3U;
    }

    g_touch_ready = true;

    return 0U;
}

/** @brief 连续读取 6 个寄存器数据：手势ID、手指数、X/Y 坐标。
 *  @param touch_info 存储读取到的触摸屏信息的结构体指针。
 *  @return uint8_t 0:成功 1:失败
 */
uint8_t Touch_Read(CST816_Info_t *touch_info)
{
    uint8_t touch_registers[6] = {0};
    uint8_t raw_gesture_value;
    GestureID_t raw_gesture_id;

    if (touch_info == NULL)
    {
        return 1U;
    }
    if (g_touch_ready == false)
    {
        return 2U;
    }

    /* 读取触摸屏寄存器数据 */
    if (Touch_ReadBytes(GestureID, touch_registers, sizeof(touch_registers)) != 0U)
    {
        return 3U;
    }

    /* 解析原始手势ID，再由门控保证一次接触只产生一次滑动。 */
    raw_gesture_value = touch_registers[0];
    switch (raw_gesture_value)
    {
    case 0x01U:
        raw_gesture_id = DOWNGLIDE;
        break;
    case 0x02U:
        raw_gesture_id = UPGLIDE;
        break;
    case 0x03U:
        raw_gesture_id = LEFTGLIDE;
        break;
    case 0x04U:
        raw_gesture_id = RIGHTGLIDE;
        break;
    case 0x05U:
        raw_gesture_id = CLICK;
        break;
    default:
        raw_gesture_id = NOGESTURE;
        break;
    }

    s_finger_count = touch_registers[1];
    g_gesture = Touch_FilterGesture(raw_gesture_id, s_finger_count);

    /* 点击位置 */
    touch_info->X_Pos = (unsigned int)(((uint16_t)(touch_registers[2] & 0x0FU) << 8) | touch_registers[3]);
    touch_info->Y_Pos = (unsigned int)(((uint16_t)(touch_registers[4] & 0x0FU) << 8) | touch_registers[5]);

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
    return s_finger_count;
}

/** @brief 进入触摸屏睡眠模式 */
uint8_t Touch_Sleep(void)
{
    uint8_t sleep_mode_value = 0x03U;

    if (g_touch_ready == false)
    {
        return 1U;
    }

    if (Touch_WriteBytes(SleepMode, &sleep_mode_value, 1U) != 0U)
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
