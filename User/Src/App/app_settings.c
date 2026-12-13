#include "app_settings.h"

#include "bl24c02f.h"
#include "eeprom_record.h"

#include "FreeRTOS.h"
#include "task.h"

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

static const uint8_t s_settings_magic[6] = {'C', 'O', 'N', 'F', 'I', 'G'};

static const uint32_t s_settings_timeout_seconds[APP_SETTINGS_TIMEOUT_COUNT] = {5U, 10U, 15U, 30U, 60U};

static AppSettings_t s_settings;          // 当前生效配置
static bool s_settings_dirty = false;     // 是否有未落盘的修改
static uint32_t s_settings_dirty_seq = 0; // 每次标记脏递增，用于识别写入期间的再次修改

/** @brief 在临界区内登记一次修改；必须由持有临界区的调用方调用 */
static void AppSettings_MarkDirtyLocked(void)
{
    s_settings_dirty = true;
    s_settings_dirty_seq++;
}

/** @brief 填充默认配置
 *  @param settings 输出配置结构体指针
 */
static void AppSettings_LoadDefaults(AppSettings_t *settings)
{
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
 *  @param settings 要写入的配置快照（不得直接读实时值，避免半新半旧）
 */
static void AppSettings_BuildRecord(uint8_t record[APP_SETTINGS_RECORD_SIZE], const AppSettings_t *settings)
{
    uint8_t flags = 0U;

    (void)memset(record, 0, APP_SETTINGS_RECORD_SIZE);

    memcpy(record, s_settings_magic, sizeof(s_settings_magic));
    record[6] = APP_SETTINGS_VERSION;
    record[7] = APP_SETTINGS_PAYLOAD_LEN;

    if (settings->wrist_wake == true)
    {
        flags |= APP_SETTINGS_FLAG_WRIST_WAKE;
    }
    if (settings->always_on == true)
    {
        flags |= APP_SETTINGS_FLAG_ALWAYS_ON;
    }

    record[8] = flags;
    record[9] = settings->brightness;
    record[10] = settings->timeout_index;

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
 *  @note 只在启动阶段由初始化任务调用，此时还没有其他任务并发访问设置。
 *        为稳妥起见，写入缓存的那一步仍在临界区内完成。
 */
bool AppSettings_Load(void)
{
    uint8_t record[APP_SETTINGS_RECORD_SIZE];
    AppSettings_t parsed; // 解析后的配置
    AppSettings_t defaults;

    AppSettings_LoadDefaults(&defaults);

    (void)memset(record, 0, sizeof(record));
    (void)memset(&parsed, 0, sizeof(parsed));

    /* 先无条件把默认值和脏标志写进缓存，再尝试用有效记录覆盖 */
    taskENTER_CRITICAL();
    s_settings = defaults;
    s_settings_dirty = false;
    taskEXIT_CRITICAL();

    if (BL24C02F_Read(APP_SETTINGS_RECORD_ADDR, record, sizeof(record)) != SENSOR_OK)
    {
        taskENTER_CRITICAL();
        s_settings_dirty = true; /* EEPROM 不可用：本次运行用默认值，稍后尝试写入 */
        taskEXIT_CRITICAL();
        return false;
    }
    if (!AppSettings_ParseRecord(record, &parsed))
    {
        taskENTER_CRITICAL();
        s_settings_dirty = true; /* 无有效记录：用默认值覆盖 */
        taskEXIT_CRITICAL();
        return false;
    }

    taskENTER_CRITICAL();
    s_settings = parsed;
    taskEXIT_CRITICAL();
    return true;
}

/** @brief 取一份当前配置的副本；修改必须走下面的 Set* 接口
 *  @param out 输出配置副本，不得为 NULL
 *  @note 返回副本而不是内部指针：调用方总是看到一组自洽的字段，
 *        不会因为被 setter 抢占而读到半新半旧的值。
 */
void AppSettings_Get(AppSettings_t *out)
{
    if (out == NULL)
    {
        return;
    }

    taskENTER_CRITICAL();
    *out = s_settings;
    taskEXIT_CRITICAL();
}

/** @brief 设置亮度：夹紧到合法范围，同值不重复置脏 */
void AppSettings_SetBrightness(uint8_t percent)
{
    if (percent < APP_SETTINGS_BRIGHTNESS_MIN)
    {
        percent = APP_SETTINGS_BRIGHTNESS_MIN;
    }
    else if (percent > APP_SETTINGS_BRIGHTNESS_MAX)
    {
        percent = APP_SETTINGS_BRIGHTNESS_MAX;
    }

    taskENTER_CRITICAL();
    if (s_settings.brightness != percent)
    {
        s_settings.brightness = percent;
        AppSettings_MarkDirtyLocked();
    }
    taskEXIT_CRITICAL();
}

/** @brief 设置亮屏时间档位：越界值忽略，同值不重复置脏 */
void AppSettings_SetTimeoutIndex(uint8_t index)
{
    if (index >= APP_SETTINGS_TIMEOUT_COUNT)
    {
        return;
    }

    taskENTER_CRITICAL();
    if (s_settings.timeout_index != index)
    {
        s_settings.timeout_index = index;
        AppSettings_MarkDirtyLocked();
    }
    taskEXIT_CRITICAL();
}

/** @brief 设置抬腕亮屏开关 */
void AppSettings_SetWristWake(bool enabled)
{
    taskENTER_CRITICAL();
    if (s_settings.wrist_wake != enabled)
    {
        s_settings.wrist_wake = enabled;
        AppSettings_MarkDirtyLocked();
    }
    taskEXIT_CRITICAL();
}

/** @brief 设置屏幕常亮开关 */
void AppSettings_SetAlwaysOn(bool enabled)
{
    taskENTER_CRITICAL();
    if (s_settings.always_on != enabled)
    {
        s_settings.always_on = enabled;
        AppSettings_MarkDirtyLocked();
    }
    taskEXIT_CRITICAL();
}

/** @brief 是否有未保存的修改 */
bool AppSettings_IsDirty(void)
{
    bool dirty;

    taskENTER_CRITICAL();
    dirty = s_settings_dirty;
    taskEXIT_CRITICAL();

    return dirty;
}

/** @brief 把缓存写入 EEPROM 并回读校验；无修改时直接返回 true
 *  @return true 表示已保存或无需保存
 */
bool AppSettings_Flush(void)
{
    uint8_t record[APP_SETTINGS_RECORD_SIZE];
    AppSettings_t snapshot;
    uint32_t seq_before;
    bool dirty;

    /* 一次临界区同时拿到“配置副本 + 对应序号 + 脏标志”，保证三者自洽 */
    taskENTER_CRITICAL();
    snapshot = s_settings;
    seq_before = s_settings_dirty_seq;
    dirty = s_settings_dirty;
    taskEXIT_CRITICAL();

    if (dirty == false)
    {
        return true; /* 没有修改，不产生写操作 */
    }
    if (!AppSettings_IsValid(&snapshot))
    {
        return false; /* 数据不合法时不写入，避免把坏值固化到 EEPROM */
    }

    AppSettings_BuildRecord(record, &snapshot); /* 用快照构建，不读实时值 */

    /* 写入并回读校验（此处允许被高优先级任务抢占修改内存配置） */
    if (!Eeprom_WriteRecordVerified(APP_SETTINGS_RECORD_ADDR, record, sizeof(record)))
    {
        return false;
    }

    /* 比较与清除必须在同一临界区内：否则在比较之后、清除之前到达的修改会被误清 */
    taskENTER_CRITICAL();
    if (s_settings_dirty_seq == seq_before)
    {
        s_settings_dirty = false;
    }
    taskEXIT_CRITICAL();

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
