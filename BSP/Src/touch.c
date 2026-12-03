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

/* ================ 触摸校准 ================ */
typedef struct
{
    int16_t offset_x;
    int16_t offset_y;
    uint32_t sum_x;
    uint32_t sum_y;
    uint8_t tap_count;
    bool active; // 是否正在进行校准
} TouchCalState_t;

static const uint8_t s_touch_cal_magic[4] = {'T', 'C', 'A', 'L'}; // 校准数据魔数
static TouchCalState_t s_touch_cal;                               // 校准状态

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

static bool Touch_CalValidOffset(int16_t offset_x, int16_t offset_y)
{
    return (offset_x >= -TOUCH_CAL_MAX_OFFSET) && (offset_x <= TOUCH_CAL_MAX_OFFSET) &&
           (offset_y >= -TOUCH_CAL_MAX_OFFSET) && (offset_y <= TOUCH_CAL_MAX_OFFSET);
}

static uint16_t Touch_CalCrc16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = 0xFFFFU;

    for (uint16_t i = 0U; i < length; i++)
    {
        crc ^= (uint16_t)data[i] << 8;
        for (uint8_t bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 0x8000U) != 0U)
            {
                crc = (uint16_t)((crc << 1) ^ 0x1021U);
            }
            else
            {
                crc = (uint16_t)(crc << 1);
            }
        }
    }

    return crc;
}

static void Touch_CalWriteU16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value & 0xFFU);
    data[1] = (uint8_t)(value >> 8);
}

static uint16_t Touch_CalReadU16(const uint8_t *data)
{
    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
}

static void Touch_CalBuildRecord(uint8_t record[TOUCH_CAL_RECORD_SIZE], int16_t offset_x, int16_t offset_y)
{
    uint16_t crc;

    (void)memset(record, 0, TOUCH_CAL_RECORD_SIZE);
    (void)memcpy(&record[0], s_touch_cal_magic, sizeof(s_touch_cal_magic));
    record[4] = TOUCH_CAL_VERSION;
    record[5] = 0U;
    Touch_CalWriteU16(&record[6], (uint16_t)offset_x);
    Touch_CalWriteU16(&record[8], (uint16_t)offset_y);
    crc = Touch_CalCrc16(record, 12U);
    Touch_CalWriteU16(&record[12], crc);
}

static bool Touch_CalParseRecord(const uint8_t record[TOUCH_CAL_RECORD_SIZE], int16_t *offset_x, int16_t *offset_y)
{
    uint16_t crc_expected;
    uint16_t crc_actual;
    uint16_t raw_x;
    uint16_t raw_y;
    int16_t parsed_x;
    int16_t parsed_y;

    if (memcmp(&record[0], s_touch_cal_magic, sizeof(s_touch_cal_magic)) != 0)
    {
        return false;
    }
    if (record[4] != TOUCH_CAL_VERSION)
    {
        return false;
    }

    crc_expected = Touch_CalReadU16(&record[12]);
    crc_actual = Touch_CalCrc16(record, 12U);
    if (crc_expected != crc_actual)
    {
        return false;
    }

    raw_x = Touch_CalReadU16(&record[6]);
    raw_y = Touch_CalReadU16(&record[8]);
    parsed_x = (raw_x <= 0x7FFFU) ? (int16_t)raw_x : (int16_t)((int32_t)raw_x - 65536);
    parsed_y = (raw_y <= 0x7FFFU) ? (int16_t)raw_y : (int16_t)((int32_t)raw_y - 65536);
    if (!Touch_CalValidOffset(parsed_x, parsed_y))
    {
        return false;
    }

    *offset_x = parsed_x;
    *offset_y = parsed_y;
    return true;
}

static bool Touch_CalSaveRecord(int16_t offset_x, int16_t offset_y)
{
    uint8_t record[TOUCH_CAL_RECORD_SIZE];
    uint8_t readback[TOUCH_CAL_RECORD_SIZE];

    Touch_CalBuildRecord(record, offset_x, offset_y);
    if (BL24C02F_Program(TOUCH_CAL_RECORD_ADDR, record, sizeof(record)) != SENSOR_OK)
    {
        return false;
    }
    if (BL24C02F_Read(TOUCH_CAL_RECORD_ADDR, readback, sizeof(readback)) != SENSOR_OK)
    {
        return false;
    }

    return memcmp(record, readback, sizeof(record)) == 0;
}

static void Touch_CalClearStorage(void)
{
    uint8_t blank[TOUCH_CAL_RECORD_SIZE] = {0};

    s_touch_cal.offset_x = 0;
    s_touch_cal.offset_y = 0;
    s_touch_cal.sum_x = 0U;
    s_touch_cal.sum_y = 0U;
    s_touch_cal.tap_count = 0U;
    s_touch_cal.active = false;

    (void)BL24C02F_Program(TOUCH_CAL_RECORD_ADDR, blank, sizeof(blank));
}

/** @brief 从 BL24C02F 加载触摸校准偏移。 */
bool Touch_CalLoad(void)
{
    uint8_t record[TOUCH_CAL_RECORD_SIZE];
    int16_t offset_x;
    int16_t offset_y;

    s_touch_cal.offset_x = 0;
    s_touch_cal.offset_y = 0;

    if (BL24C02F_Read(TOUCH_CAL_RECORD_ADDR, record, sizeof(record)) != SENSOR_OK)
    {
        return false;
    }
    if (!Touch_CalParseRecord(record, &offset_x, &offset_y))
    {
        return false;
    }

    s_touch_cal.offset_x = offset_x;
    s_touch_cal.offset_y = offset_y;
    return true;
}

/** @brief 开始收集 5 个校准点击。 */
void Touch_CalBegin(void)
{
    Touch_CalClearStorage();
    s_touch_cal.sum_x = 0U;
    s_touch_cal.sum_y = 0U;
    s_touch_cal.tap_count = 0U;
    s_touch_cal.active = true;
}

/** @brief 结束校准模式，保留已经得到的偏移。 */
void Touch_CalEnd(void)
{
    s_touch_cal.sum_x = 0U;
    s_touch_cal.sum_y = 0U;
    s_touch_cal.tap_count = 0U;
    s_touch_cal.active = false;
}

/** @brief 记录一次点击；第 5 次点击后计算、保存并返回结果。 */
uint8_t Touch_CalAddPoint(uint16_t raw_x, uint16_t raw_y)
{
    uint32_t average_x;
    uint32_t average_y;
    int16_t offset_x;
    int16_t offset_y;

    if ((s_touch_cal.active == false) ||
        (s_touch_cal.tap_count >= TOUCH_CAL_TAP_COUNT))
    {
        return s_touch_cal.tap_count;
    }

    /* 点击区域必须在目标框内 */
    if (((int32_t)raw_x < ((int32_t)(LCD_WIDTH / 2U) - (int32_t)TOUCH_CAL_TARGET_HALF_SIZE)) ||
        ((int32_t)raw_x > ((int32_t)(LCD_WIDTH / 2U) + (int32_t)TOUCH_CAL_TARGET_HALF_SIZE)) ||
        ((int32_t)raw_y < ((int32_t)(LCD_HEIGHT / 2U) - (int32_t)TOUCH_CAL_TARGET_HALF_SIZE)) ||
        ((int32_t)raw_y > ((int32_t)(LCD_HEIGHT / 2U) + (int32_t)TOUCH_CAL_TARGET_HALF_SIZE)))
    {
        return s_touch_cal.tap_count;
    }

    s_touch_cal.sum_x += raw_x;
    s_touch_cal.sum_y += raw_y;
    s_touch_cal.tap_count++;

    if (s_touch_cal.tap_count < TOUCH_CAL_TAP_COUNT)
    {
        return s_touch_cal.tap_count;
    }

    average_x = s_touch_cal.sum_x / TOUCH_CAL_TAP_COUNT;
    average_y = s_touch_cal.sum_y / TOUCH_CAL_TAP_COUNT;
    offset_x = (int16_t)((int32_t)(LCD_WIDTH / 2U) - (int32_t)average_x);
    offset_y = (int16_t)((int32_t)(LCD_HEIGHT / 2U) - (int32_t)average_y);

    if (!Touch_CalValidOffset(offset_x, offset_y))
    {
        s_touch_cal.sum_x = 0U;
        s_touch_cal.sum_y = 0U;
        s_touch_cal.tap_count = 0U;
        return 0U;
    }

    s_touch_cal.offset_x = offset_x;
    s_touch_cal.offset_y = offset_y;

    (void)Touch_CalSaveRecord(offset_x, offset_y);
    return s_touch_cal.tap_count;
}

bool Touch_CalIsActive(void)
{
    return s_touch_cal.active;
}

/** @brief 对原始坐标应用校准偏移并限制在屏幕范围内。 */
static void Touch_CalApply(uint16_t raw_x, uint16_t raw_y, uint16_t *x, uint16_t *y)
{
    int32_t calibrated_x;
    int32_t calibrated_y;

    if ((x == NULL) || (y == NULL))
    {
        return;
    }

    calibrated_x = (int32_t)raw_x + s_touch_cal.offset_x;
    calibrated_y = (int32_t)raw_y + s_touch_cal.offset_y;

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

uint8_t Touch_ReadRegister(uint8_t register_address)
{
    uint8_t register_value = 0U;

    if (Touch_ReadBytes(register_address, &register_value, 1U) != SENSOR_OK)
    {
        return 0U;
    }

    return register_value;
}

Sensor_Status_t Touch_WriteRegister(uint8_t register_address, uint8_t register_value)
{
    return Touch_WriteBytes(register_address, &register_value, 1U);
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

    /* 校准期间返回原始坐标，正常输入直接应用偏移。 */
    raw_x = (uint16_t)(((uint16_t)(touch_registers[2] & 0x0FU) << 8) | touch_registers[3]);
    raw_y = (uint16_t)(((uint16_t)(touch_registers[4] & 0x0FU) << 8) | touch_registers[5]);

    if (s_touch_cal.active == true)
    {
        calibrated_x = raw_x;
        calibrated_y = raw_y;
    }
    else
    {
        Touch_CalApply(raw_x, raw_y, &calibrated_x, &calibrated_y);
    }

    touch_info->X_Pos = (unsigned int)calibrated_x;
    touch_info->Y_Pos = (unsigned int)calibrated_y;

    goto exit;

exit:
    Touch_Unlock();
    return ret;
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
