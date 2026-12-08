#include "app_settings.h"

#include "bl24c02f.h"
#include "eeprom_record.h"

#include <string.h>

/* 显示设置记录布局（16 字节，CRC 覆盖 0..13）：
 *   [0..5]   魔术 'C' 'O' 'N' 'F' 'I' 'G'
 *   [6]      版本
 *   [7]      负载长度
 *   [8]      flags: bit0 抬腕亮屏，bit1 屏幕常亮
 *   [9]      亮度 10-100
 *   [10]     亮屏时间索引 0-4
 *   [11..13] 保留（必须为 0，供未来字段使用）
 *   [14..15] CRC16
 */
#define APP_SETTINGS_VERSION 1U
#define APP_SETTINGS_PAYLOAD_LEN 3U
#define APP_SETTINGS_CRC_OFFSET 14U
#define APP_SETTINGS_CRC_SPAN 14U

#define APP_SETTINGS_FLAG_WRIST_WAKE (1U << 0)
#define APP_SETTINGS_FLAG_ALWAYS_ON (1U << 1)
#define APP_SETTINGS_KNOWN_FLAGS (APP_SETTINGS_FLAG_WRIST_WAKE | APP_SETTINGS_FLAG_ALWAYS_ON)

#define APP_SETTINGS_DEFAULT_BRIGHTNESS 100U  // 与 TASK_INIT_BACKLIGHT_PERCENT 保持一致
#define APP_SETTINGS_DEFAULT_TIMEOUT_INDEX 2U // 默认 15 秒

static const uint8_t s_settings_magic[6] = {'C', 'O', 'N', 'F', 'I', 'G'};

static const uint32_t s_settings_timeout_seconds[APP_SETTINGS_TIMEOUT_COUNT] = {5U, 10U, 15U, 30U, 60U};

static AppSettings_t s_settings;      // 当前生效配置
static bool s_settings_dirty = false; // 是否有未落盘的修改

/** @brief 填充默认配置
 *  @param settings 输出配置结构体指针
 */
void AppSettings_LoadDefaults(AppSettings_t *settings)
{
    if (settings == NULL)
    {
        return;
    }

    settings->brightness = APP_SETTINGS_DEFAULT_BRIGHTNESS;
    settings->timeout_index = APP_SETTINGS_DEFAULT_TIMEOUT_INDEX;
    settings->wrist_wake = false;
    settings->always_on = false;
}

/** @brief 判断配置字段是否都在合法范围内
 *  @param settings 输入配置结构体指针
 *  @return 是否合法
 */
static bool AppSettings_IsValid(const AppSettings_t *settings)
{
    if (settings->brightness < APP_SETTINGS_BRIGHTNESS_MIN)
    {
        return false;
    }
    if (settings->brightness > APP_SETTINGS_BRIGHTNESS_MAX)
    {
        return false;
    }

    return settings->timeout_index < APP_SETTINGS_TIMEOUT_COUNT;
}

/** @brief 构建一条完整的设置记录
 *  @param record 输出记录缓冲区
 */
static void AppSettings_BuildRecord(uint8_t record[APP_SETTINGS_RECORD_SIZE])
{
    uint8_t flags = 0U;

    (void)memset(record, 0, APP_SETTINGS_RECORD_SIZE);

    memcpy(record, s_settings_magic, sizeof(s_settings_magic));
    record[6] = APP_SETTINGS_VERSION;
    record[7] = APP_SETTINGS_PAYLOAD_LEN;

    if (s_settings.wrist_wake == true)
    {
        flags |= APP_SETTINGS_FLAG_WRIST_WAKE;
    }
    if (s_settings.always_on == true)
    {
        flags |= APP_SETTINGS_FLAG_ALWAYS_ON;
    }

    record[8] = flags;
    record[9] = s_settings.brightness;
    record[10] = s_settings.timeout_index;

    Eeprom_AppendCrc16At(record, APP_SETTINGS_RECORD_SIZE, APP_SETTINGS_CRC_OFFSET, APP_SETTINGS_CRC_SPAN);
}

/** @brief 解析记录到输出配置
 *  @param record 输入记录缓冲区
 *  @param out 输出配置结构体指针
 *  @return 是否有效解析
 */
static bool AppSettings_ParseRecord(const uint8_t record[APP_SETTINGS_RECORD_SIZE], AppSettings_t *out)
{
    uint8_t flags;

    if (!Eeprom_RecordHeaderMatches(record, APP_SETTINGS_RECORD_SIZE, s_settings_magic, sizeof(s_settings_magic), APP_SETTINGS_VERSION))
    {
        return false;
    }
    if (record[7] != APP_SETTINGS_PAYLOAD_LEN)
    {
        return false;
    }
    if (!Eeprom_RecordCrcMatchesAt(record, APP_SETTINGS_RECORD_SIZE, APP_SETTINGS_CRC_OFFSET, APP_SETTINGS_CRC_SPAN))
    {
        return false;
    }

    flags = record[8];
    if ((flags & (uint8_t)(~APP_SETTINGS_KNOWN_FLAGS)) != 0U)
    {
        return false; /* 拒绝来自更新版本的未知标志 */
    }

    out->brightness = record[9];
    out->timeout_index = record[10];
    out->wrist_wake = ((flags & APP_SETTINGS_FLAG_WRIST_WAKE) != 0U);
    out->always_on = ((flags & APP_SETTINGS_FLAG_ALWAYS_ON) != 0U);

    return AppSettings_IsValid(out);
}

/** @brief 从 EEPROM 加载配置到内部缓存
 *  @return 是否成功加载有效配置记录
 */
bool AppSettings_Load(void)
{
    uint8_t record[APP_SETTINGS_RECORD_SIZE];
    AppSettings_t parsed; // 解析后的配置

    AppSettings_LoadDefaults(&s_settings); /* 先加载默认值，再加载记录 */
    s_settings_dirty = false;

    (void)memset(record, 0, sizeof(record));
    (void)memset(&parsed, 0, sizeof(parsed));

    if (BL24C02F_Read(APP_SETTINGS_RECORD_ADDR, record, sizeof(record)) != SENSOR_OK)
    {
        s_settings_dirty = true; // EEPROM 不可用：本次运行用默认值，稍后尝试写入
        return false;
    }
    if (!AppSettings_ParseRecord(record, &parsed))
    {
        s_settings_dirty = true; // 无有效记录：用默认值覆盖
        return false;
    }

    s_settings = parsed;
    return true;
}

/** @brief 取内部缓存（仅显示任务修改，其他任务只读） */
AppSettings_t *AppSettings_Get(void)
{
    return &s_settings;
}

/** @brief 标记配置已修改，等待落盘 */
void AppSettings_MarkDirty(void)
{
    s_settings_dirty = true;
}

/** @brief 是否有未保存的修改 */
bool AppSettings_IsDirty(void)
{
    return s_settings_dirty;
}

/** @brief 把缓存写入 EEPROM 并回读校验；无修改时直接返回 true
 *  @return true 表示已保存或无需保存
 */
bool AppSettings_Flush(void)
{
    uint8_t record[APP_SETTINGS_RECORD_SIZE];
    uint8_t readback[APP_SETTINGS_RECORD_SIZE];

    if (s_settings_dirty == false)
    {
        return true; // 没有修改，不产生写操作
    }
    if (!AppSettings_IsValid(&s_settings))
    {
        return false; // 数据不合法时不写入，避免把坏值固化到 EEPROM
    }

    AppSettings_BuildRecord(record); /* 构建记录 */

    /* 写入 EEPROM */
    if (BL24C02F_Program(APP_SETTINGS_RECORD_ADDR, record, sizeof(record)) != SENSOR_OK)
    {
        return false;
    }

    /* 校验写入是否成功 */
    (void)memset(readback, 0, sizeof(readback));
    if (BL24C02F_Read(APP_SETTINGS_RECORD_ADDR, readback, sizeof(readback)) != SENSOR_OK)
    {
        return false;
    }
    if (memcmp(record, readback, sizeof(record)) != 0)
    {
        return false;
    }

    s_settings_dirty = false;

    return true;
}

/** @brief 亮屏时间档位对应的毫秒数
 *  @param timeout_index 亮屏时间档位索引
 *  @return 亮屏时间毫秒数
 */
uint32_t AppSettings_GetTimeoutMs(uint8_t timeout_index)
{
    if (timeout_index >= APP_SETTINGS_TIMEOUT_COUNT)
    {
        timeout_index = APP_SETTINGS_DEFAULT_TIMEOUT_INDEX;
    }

    return s_settings_timeout_seconds[timeout_index] * 1000U;
}
