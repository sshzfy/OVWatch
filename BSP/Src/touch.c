#include "touch.h"

#include "soft_i2c.h"
#include "bl24c02f.h"
#include "lcd.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <string.h>

static Soft_I2C_t s_touch_i2c =
    {
        .scl_gpio = TOUCH_SCL_GPIO_Port,
        .sda_gpio = TOUCH_SDA_GPIO_Port,
        .scl_pin = TOUCH_SCL_Pin,
        .sda_pin = TOUCH_SDA_Pin,
        .mutex = NULL,
};

volatile bool s_touch_ready = false;      // 触摸屏是否初始化完成
static uint8_t s_finger_count = 0U;       // 当前触摸屏手指数量
static GestureID_t s_gesture = NOGESTURE; // 检测到的触摸屏手势

static bool s_gesture_armed = true; // 是否允许发布新的滑动手势
static bool s_release_seen = false; // 是否已经检测到松手

static SemaphoreHandle_t s_touch_mutex = NULL; // 触摸设备事务锁

static int16_t s_cal_offset_x = 0; // 校准偏移量 X 轴
static int16_t s_cal_offset_y = 0; // 校准偏移量 Y 轴

static uint8_t Touch_CreateMutex(void)
{
    if ((s_touch_mutex == NULL) && (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        s_touch_mutex = xSemaphoreCreateMutex();
    }

    Soft_I2C_MutexCreate(&s_touch_i2c);

    return ((s_touch_mutex != NULL) && (s_touch_i2c.mutex != NULL)) ? 1U : 0U;
}

static uint8_t Touch_Lock(void)
{
    if (s_touch_mutex == NULL)
    {
        return 0U;
    }

    return (xSemaphoreTake(s_touch_mutex, portMAX_DELAY) == pdTRUE) ? 1U : 0U;
}

static void Touch_Unlock(void)
{
    if (s_touch_mutex != NULL)
    {
        (void)xSemaphoreGive(s_touch_mutex);
    }
}

/* ================ 手势识别 ================== */

/** @brief 判断是否为滑动手势 */
static bool Touch_GestureIsSwipe(GestureID_t gesture_id)
{
    return (gesture_id == UPGLIDE) || (gesture_id == DOWNGLIDE) ||
           (gesture_id == LEFTGLIDE) || (gesture_id == RIGHTGLIDE);
}

/** @brief 过滤滑动手势，同一次接触期间只发布一次。
 *  @param raw_gesture_id 原始手势ID
 *  @param finger_count 当前触摸屏手指数量
 *  @return GestureID_t 过滤后的手势ID
 */
static GestureID_t Touch_FilterGesture(GestureID_t raw_gesture_id, uint8_t finger_count)
{
    bool is_pressed = (finger_count != 0U) && (finger_count != 0xFFU); // 判断是否按下

    if (is_pressed == false)
    {
        s_release_seen = true;
    }

    /* 未发布新的滑动手势，才允许下一次物理滑动触发。 */
    if ((s_gesture_armed == false) &&
        (s_release_seen == true) &&
        (raw_gesture_id == NOGESTURE))
    {
        s_gesture_armed = true; // 允许发布新的滑动手势
        s_release_seen = false; // 重置松手标志
    }

    /* 滑动手势触发后，禁止发布新的滑动手势，直到松手后 GestureID 回到 0。 */
    if ((s_gesture_armed == true) && Touch_GestureIsSwipe(raw_gesture_id))
    {
        s_gesture_armed = false;                // 禁止发布新的滑动手势
        s_release_seen = (is_pressed == false); // 记录本次手势是否已在松手后读取
        return raw_gesture_id;
    }

    return NOGESTURE;
}

static Sensor_Status_t Touch_ReadBytes(uint8_t register_address, uint8_t *data_buffer, uint8_t data_length)
{
    if (Soft_I2C_ReceiveBytes(&s_touch_i2c, Device_Addr, register_address, data_buffer, data_length) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    return SENSOR_OK;
}

static Sensor_Status_t Touch_WriteBytes(uint8_t register_address, uint8_t *data_buffer, uint8_t data_length)
{
    if (Soft_I2C_SendBytes(&s_touch_i2c, Device_Addr, register_address, data_buffer, data_length) != SENSOR_OK)
    {
        return SENSOR_ERR_I2C;
    }

    return SENSOR_OK;
}

/** @brief 复位触摸屏控制器。 */
void Touch_Reset(void)
{
    HAL_GPIO_WritePin(TOUCH_RST_GPIO_Port, TOUCH_RST_Pin, GPIO_PIN_RESET);
    vTaskDelay(pdMS_TO_TICKS(10U));
    HAL_GPIO_WritePin(TOUCH_RST_GPIO_Port, TOUCH_RST_Pin, GPIO_PIN_SET);
    vTaskDelay(pdMS_TO_TICKS(100U));
}

/** @brief 初始化触摸屏控制器：
 *         配置 GPIO/软件 I2C、复位、校验芯片 ID
 *         设置手势掩模式、关闭自动睡眠模式。
 *  @return Sensor_Status_t SENSOR_OK 成功，其他值见 sensor_status.h
 */
Sensor_Status_t Touch_Init(void)
{
    Sensor_Status_t ret = SENSOR_OK;
    uint8_t chip_id = 0U;
    uint8_t motion_mask_value = (uint8_t)M_DISABLE;
    uint8_t disable_auto_sleep = 1U; // 关闭自动睡眠模式

    s_touch_ready = false;
    s_gesture = NOGESTURE;
    s_finger_count = 0U;
    s_gesture_armed = true;
    s_release_seen = false;

    Soft_I2C_Init(&s_touch_i2c);

    if (Touch_CreateMutex() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }
    if (Touch_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    Touch_Reset();

    /* 由于不清楚触摸屏控制器的芯片 ID，所以校验是否为三种芯片中的一个。 */
    if (Touch_ReadBytes(ChipID, &chip_id, 1U) != SENSOR_OK)
    {
        ret = SENSOR_ERR_I2C;
        goto exit;
    }
    if ((chip_id != CST816S) &&
        (chip_id != CST816T) &&
        (chip_id != CST816D))
    {
        ret = SENSOR_ERR_ID;
        goto exit;
    }

    /* 只保留单击和普通滑动手势，关闭双击及连续动作。 */
    if (Touch_WriteBytes(MotionMask, &motion_mask_value, 1U) != SENSOR_OK)
    {
        ret = SENSOR_ERR_I2C;
        goto exit;
    }

    /* 关闭自动睡眠模式 */
    if (Touch_WriteBytes(DisAutoSleep, &disable_auto_sleep, 1U) != SENSOR_OK)
    {
        ret = SENSOR_ERR_I2C;
        goto exit;
    }

    s_touch_ready = true;

    goto exit;

exit:
    Touch_Unlock();
    return ret;
}

/** @brief 对原始坐标应用校准偏移并限制在屏幕范围内
 *  @param raw_x 原始 X 坐标，raw_y 原始 Y 坐标
 *  @param x 校准后的 X 坐标指针，y 校准后的 Y 坐标指针
 */
static void Touch_ApplyOffset(uint16_t raw_x, uint16_t raw_y, uint16_t *x, uint16_t *y)
{
    int32_t calibrated_x;
    int32_t calibrated_y;

    if ((x == NULL) || (y == NULL))
    {
        return;
    }

    calibrated_x = (int32_t)raw_x + s_cal_offset_x;
    calibrated_y = (int32_t)raw_y + s_cal_offset_y;

    if (calibrated_x < 0)
    {
        calibrated_x = 0;
    }
    else if (calibrated_x >= (int32_t)LCD_WIDTH)
    {
        calibrated_x = (int32_t)LCD_WIDTH - 1;
    }

    if (calibrated_y < 0)
    {
        calibrated_y = 0;
    }
    else if (calibrated_y >= (int32_t)LCD_HEIGHT)
    {
        calibrated_y = (int32_t)LCD_HEIGHT - 1;
    }

    *x = (uint16_t)calibrated_x;
    *y = (uint16_t)calibrated_y;
}

/** @brief 连续读取 6 个寄存器数据：手势ID、手指数、X/Y 坐标。
 *  @param touch_info 存储读取到的触摸屏信息的结构体指针。
 *  @return Sensor_Status_t SENSOR_OK 成功，其他值见 sensor_status.h
 */
Sensor_Status_t Touch_Read(CST816_Info_t *touch_info)
{
    Sensor_Status_t ret = SENSOR_OK;
    uint8_t touch_registers[6] = {0};
    uint8_t raw_gesture_value;
    GestureID_t raw_gesture_id;
    uint16_t raw_x;
    uint16_t raw_y;
    uint16_t calibrated_x;
    uint16_t calibrated_y;

    if (touch_info == NULL)
    {
        return SENSOR_ERR_PARAM;
    }
    if (s_touch_ready == false)
    {
        return SENSOR_ERR_NOT_INITIALIZED;
    }

    if (Touch_Lock() == 0U)
        return SENSOR_ERR_MUTEX;

    /* 读取触摸屏寄存器数据 */
    if (Touch_ReadBytes(GestureID, touch_registers, sizeof(touch_registers)) != SENSOR_OK)
    {
        ret = SENSOR_ERR_I2C;
        goto exit;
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
    s_gesture = Touch_FilterGesture(raw_gesture_id, s_finger_count);

    raw_x = (uint16_t)(((uint16_t)(touch_registers[2] & 0x0FU) << 8) | touch_registers[3]);
    raw_y = (uint16_t)(((uint16_t)(touch_registers[4] & 0x0FU) << 8) | touch_registers[5]);

    Touch_ApplyOffset(raw_x, raw_y, &calibrated_x, &calibrated_y);

    touch_info->X_Pos = (unsigned int)calibrated_x;
    touch_info->Y_Pos = (unsigned int)calibrated_y;

    goto exit;

exit:
    Touch_Unlock();
    return ret;
}

/** @brief 设置校准偏移；由触摸校准模块在加载或校准完成时推入
 *  @param offset_x 横向偏移，单位像素
 *  @param offset_y 纵向偏移，单位像素
 */
void Touch_SetCalOffset(int16_t offset_x, int16_t offset_y)
{
    s_cal_offset_x = offset_x;
    s_cal_offset_y = offset_y;
}

/** @brief 返回最近一次解析出的手势。 */
GestureID_t Touch_GetGesture(void)
{
    return s_gesture;
}

/** @brief 返回最近一次采样得到的手指数量。 */
uint8_t Touch_GetFingerNum(void)
{
    return s_finger_count;
}

/** @brief 进入触摸屏睡眠模式 */
Sensor_Status_t Touch_Sleep(void)
{
    uint8_t sleep_mode_value = 0x03U;
    Sensor_Status_t ret = SENSOR_OK;

    if (s_touch_ready == false)
    {
        return SENSOR_ERR_NOT_INITIALIZED;
    }

    if (Touch_Lock() == 0U)
    {
        return SENSOR_ERR_MUTEX;
    }

    if (Touch_WriteBytes(SleepMode, &sleep_mode_value, 1U) != SENSOR_OK)
    {
        ret = SENSOR_ERR_I2C;
        goto exit;
    }

    s_touch_ready = false;

    goto exit;

exit:
    Touch_Unlock();
    return ret;
}

/** @brief 从触摸屏睡眠模式唤醒。 */
Sensor_Status_t Touch_Wakeup(void)
{
    return Touch_Init();
}
