#include "touch_cal.h"

#include "bl24c02f.h"
#include "eeprom_record.h"
#include "lcd.h"
#include "touch.h"

#include <string.h>

/* 记录布局：
 *   [0..3]   魔术 'T' 'C' 'A' 'L'
 *   [4]      版本
 *   [5]      保留
 *   [6..7]   offset_x（小端，int16）
 *   [8..9]   offset_y（小端，int16）
 *   [10..11] 保留
 *   [12..13] CRC16（覆盖 0..11）
 *   [14..15] 保留
 */

typedef struct
{
    int16_t offset_x; // 当前生效的偏移
    int16_t offset_y;
    uint32_t sum_x; // 本次校准的坐标累加
    uint32_t sum_y;
    uint8_t tap_count;
    bool active;       // 是否正在校准
    bool save_pending; // 是否有待写入 EEPROM 的偏移
} TouchCalState_t;

static const uint8_t s_touch_cal_magic[4] = {'T', 'C', 'A', 'L'};
static TouchCalState_t s_touch_cal;

/** @brief 偏移是否在允许范围内 */
static bool TouchCal_ValidOffset(int16_t offset_x, int16_t offset_y)
{
    return (offset_x >= -TOUCH_CAL_MAX_OFFSET) && (offset_x <= TOUCH_CAL_MAX_OFFSET) &&
           (offset_y >= -TOUCH_CAL_MAX_OFFSET) && (offset_y <= TOUCH_CAL_MAX_OFFSET);
}

/** @brief 把偏移推送给触摸驱动，驱动在采样时直接应用 */
static void TouchCal_ApplyToDriver(int16_t offset_x, int16_t offset_y)
{
    Touch_SetCalOffset(offset_x, offset_y);
}

/** @brief 把当前偏移清零（驱动也同步清零） */
static void TouchCal_ResetOffset(void)
{
    s_touch_cal.offset_x = 0;
    s_touch_cal.offset_y = 0;
    TouchCal_ApplyToDriver(0, 0);
}

/* 记录布局常量：与 record.c 中的说明保持一致 */
#define TOUCH_CAL_CRC_OFFSET 12U // CRC 字段偏移
#define TOUCH_CAL_CRC_SPAN   12U // CRC 覆盖字节数（[0,12)）

/** @brief 构建一条完整的校准记录 */
static void TouchCal_BuildRecord(uint8_t record[TOUCH_CAL_RECORD_SIZE], int16_t offset_x, int16_t offset_y)
{
    (void)memset(record, 0, TOUCH_CAL_RECORD_SIZE);
    (void)memcpy(&record[0], s_touch_cal_magic, sizeof(s_touch_cal_magic)); /* 写入魔数 */
    record[4] = TOUCH_CAL_VERSION;                                          /* 写入版本 */
    record[5] = 0U;
    Eeprom_WriteU16(&record[6], offset_x); /* 写入 x 偏移 */
    Eeprom_WriteU16(&record[8], offset_y); /* 写入 y 偏移 */

    Eeprom_AppendCrc16At(record, TOUCH_CAL_RECORD_SIZE, TOUCH_CAL_CRC_OFFSET, TOUCH_CAL_CRC_SPAN);
}

/** @brief 解析一条校准记录；失败时不修改输出 */
static bool TouchCal_ParseRecord(const uint8_t record[TOUCH_CAL_RECORD_SIZE], int16_t *offset_x, int16_t *offset_y)
{
    uint16_t raw_x;
    uint16_t raw_y;
    int16_t parsed_x;
    int16_t parsed_y;

    if (!Eeprom_RecordHeaderMatches(record, TOUCH_CAL_RECORD_SIZE, s_touch_cal_magic, sizeof(s_touch_cal_magic), TOUCH_CAL_VERSION))
    {
        return false;
    }
    if (!Eeprom_RecordCrcMatchesAt(record, TOUCH_CAL_RECORD_SIZE, TOUCH_CAL_CRC_OFFSET, TOUCH_CAL_CRC_SPAN))
    {
        return false;
    }

    raw_x = Eeprom_ReadU16(&record[6]);
    raw_y = Eeprom_ReadU16(&record[8]);
    parsed_x = (raw_x <= 0x7FFFU) ? (int16_t)raw_x : (int16_t)((int32_t)raw_x - 65536);
    parsed_y = (raw_y <= 0x7FFFU) ? (int16_t)raw_y : (int16_t)((int32_t)raw_y - 65536);

    if (!TouchCal_ValidOffset(parsed_x, parsed_y))
    {
        return false;
    }

    *offset_x = parsed_x;
    *offset_y = parsed_y;

    return true;
}

/** @brief 写入一条记录并回读比对
 *  @param offset_x 偏移 x
 *  @param offset_y 偏移 y
 *  @return true 成功
 */
static bool TouchCal_SaveRecord(int16_t offset_x, int16_t offset_y)
{
    uint8_t record[TOUCH_CAL_RECORD_SIZE];

    TouchCal_BuildRecord(record, offset_x, offset_y);

    return Eeprom_WriteRecordVerified(TOUCH_CAL_RECORD_ADDR, record, sizeof(record));
}

/** @brief 从 EEPROM 加载校准偏移；失败时偏移归零
 *  @return true 表示加载到有效记录
 */
bool TouchCal_Load(void)
{
    uint8_t record[TOUCH_CAL_RECORD_SIZE];
    int16_t offset_x = 0;
    int16_t offset_y = 0;

    TouchCal_ResetOffset(); /* 先清零偏移，再加载 */

    if (BL24C02F_Read(TOUCH_CAL_RECORD_ADDR, record, sizeof(record)) != SENSOR_OK)
    {
        return false;
    }
    if (!TouchCal_ParseRecord(record, &offset_x, &offset_y))
    {
        return false;
    }

    s_touch_cal.offset_x = offset_x;
    s_touch_cal.offset_y = offset_y;
    TouchCal_ApplyToDriver(offset_x, offset_y); /* 加载到驱动 */

    return true;
}

/** @brief 开始一次新校准（清空累加状态，但不擦除旧 EEPROM 记录） */
void TouchCal_Begin(void)
{
    s_touch_cal.sum_x = 0U;
    s_touch_cal.sum_y = 0U;
    s_touch_cal.tap_count = 0U;
    s_touch_cal.active = true;

    TouchCal_ApplyToDriver(0, 0); /* 校准期间需要原始坐标，把驱动侧偏移临时清零 */
}

/** @brief 结束校准模式，保留已经生效的偏移 */
void TouchCal_End(void)
{
    s_touch_cal.sum_x = 0U;
    s_touch_cal.sum_y = 0U;
    s_touch_cal.tap_count = 0U;
    s_touch_cal.active = false;

    TouchCal_ApplyToDriver(s_touch_cal.offset_x, s_touch_cal.offset_y); /* 恢复已生效的偏移 */
}

/** @brief 记录一次点击；集满 5 点后计算偏移并保存
 *  @param raw_x 触摸原始坐标 X
 *  @param raw_y 触摸原始坐标 Y
 *  @return 当前已收集的有效点击数（0..5）
 */
uint8_t TouchCal_AddPoint(uint16_t raw_x, uint16_t raw_y)
{
    uint32_t average_x;
    uint32_t average_y;
    int16_t offset_x;
    int16_t offset_y;

    if ((s_touch_cal.active == false) || (s_touch_cal.tap_count >= TOUCH_CAL_TAP_COUNT))
    {
        return s_touch_cal.tap_count;
    }

    /* 点击必须落在屏幕中心的目标框内 */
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

    /* 超出允许范围：丢弃本轮采样，让用户重新点击 */
    if (!TouchCal_ValidOffset(offset_x, offset_y))
    {
        s_touch_cal.sum_x = 0U;
        s_touch_cal.sum_y = 0U;
        s_touch_cal.tap_count = 0U;
        return 0U;
    }

    s_touch_cal.offset_x = offset_x;
    s_touch_cal.offset_y = offset_y;

    /* 新偏移立即生效；落盘交给后台保存任务，避免在校准流程里阻塞 */
    TouchCal_ApplyToDriver(offset_x, offset_y);
    s_touch_cal.save_pending = true;

    return s_touch_cal.tap_count;
}

/** @brief 把待写的校准偏移写入 EEPROM 并回读校验
 *  @return true 表示已保存或无需保存
 *  @note 仅在后台保存任务中调用。写入失败时保留待写标志，
 *        已生效的偏移不回滚（方案 A：写失败不等于校准失败）。
 */
bool TouchCal_Flush(void)
{
    if (s_touch_cal.save_pending == false)
    {
        return true; /* 没有待写数据，不产生写操作 */
    }

    if (!TouchCal_SaveRecord(s_touch_cal.offset_x, s_touch_cal.offset_y))
    {
        return false; /* 保留 save_pending，等下一次重试 */
    }

    s_touch_cal.save_pending = false;
    return true;
}

/** @brief 是否有待写入的校准数据 */
bool TouchCal_IsSavePending(void)
{
    return s_touch_cal.save_pending;
}

/** @brief 是否正在校准中 */
bool TouchCal_IsActive(void)
{
    return s_touch_cal.active;
}
