#include "app_config.h"

#include "eeprom_record.h"

#include "FreeRTOS.h"
#include "task.h"

#include <string.h>

/* 显示设置记录布局（16 字节，CRC 覆盖 0..13）：
 *   [0..5]   魔术 'C' 'O' 'N' 'F' 'I' 'G'
 *   [6]      版本
 *   [7]      保留
 *   [8]      flags: bit0 抬腕亮屏，bit1 屏幕常亮
 *   [9]      亮度 10-100
 *   [10]     亮屏时间索引 0-4
 *   [11..13] 保留
 *   [14..15] CRC16
 */
#define APP_CONFIG_VERSION 1U
#define APP_CONFIG_CRC_OFFSET 14U

#define APP_CONFIG_FLAG_WRIST_WAKE (1U << 0)
#define APP_CONFIG_FLAG_ALWAYS_ON (1U << 1)
#define APP_CONFIG_KNOWN_FLAGS (APP_CONFIG_FLAG_WRIST_WAKE | APP_CONFIG_FLAG_ALWAYS_ON)

static const uint8_t s_config_magic[6] = {'C', 'O', 'N', 'F', 'I', 'G'};

static const uint32_t s_config_timeout_seconds[APP_CONFIG_TIMEOUT_COUNT] = {5U, 10U, 15U, 30U, 60U};

static AppConfig_t s_config;                 // 当前生效配置
static bool s_config_dirty = false;          // 是否有未落盘的修改
static uint32_t s_config_dirty_seq = 0;      // 每次标记脏递增，用于识别写入期间的再次修改
static bool s_config_save_requested = false; // 离开 Config 页后待显示任务转发的保存请求

/* ================ 默认值与合法性 ================ */

/** @brief 填充默认配置
 *  @param settings 输出配置结构体指针
 */
static void AppConfig_LoadDefaults(AppConfig_t *settings)
{
    settings->brightness = APP_CONFIG_DEFAULT_BRIGHTNESS;
    settings->timeout_index = APP_CONFIG_DEFAULT_TIMEOUT_INDEX;
    settings->wrist_wake = false;
    settings->always_on = false;
}

/** @brief 判断配置字段是否都在合法范围内
 *  @param settings 输入配置结构体指针
 *  @return 是否合法
 */
static bool AppConfig_IsValid(const AppConfig_t *settings)
{
    if (settings->brightness < APP_CONFIG_BRIGHTNESS_MIN)
    {
        return false;
    }
    if (settings->brightness > APP_CONFIG_BRIGHTNESS_MAX)
    {
        return false;
    }

    return settings->timeout_index < APP_CONFIG_TIMEOUT_COUNT;
}

/* ================ 记录编解码 ================ */

/** @brief 构建一条完整的设置记录
 *  @param record 输出记录缓冲区
 *  @param settings 要写入的配置快照
 */
static void AppConfig_BuildRecord(uint8_t record[APP_CONFIG_RECORD_SIZE], const AppConfig_t *settings)
{
    uint8_t flags = 0U;

    (void)memset(record, 0, APP_CONFIG_RECORD_SIZE);

    memcpy(record, s_config_magic, sizeof(s_config_magic));
    record[6] = APP_CONFIG_VERSION;

    if (settings->wrist_wake == true)
    {
        flags |= APP_CONFIG_FLAG_WRIST_WAKE;
    }
    if (settings->always_on == true)
    {
        flags |= APP_CONFIG_FLAG_ALWAYS_ON;
    }

    record[8] = flags;
    record[9] = settings->brightness;
    record[10] = settings->timeout_index;

    Eeprom_AppendCrc16(record, APP_CONFIG_CRC_OFFSET);
}

/** @brief 解析记录到输出配置
 *  @param record 输入记录缓冲区
 *  @param out 输出配置结构体指针
 *  @return 是否有效解析
 */
static bool AppConfig_ParseRecord(const uint8_t record[APP_CONFIG_RECORD_SIZE], AppConfig_t *out)
{
    uint8_t flags;

    if (!Eeprom_RecordHeaderMatches(record, s_config_magic, sizeof(s_config_magic), APP_CONFIG_VERSION))
    {
        return false;
    }
    if (!Eeprom_RecordCrcMatches(record, APP_CONFIG_CRC_OFFSET))
    {
        return false;
    }

    flags = record[8];
    if ((flags & (uint8_t)(~APP_CONFIG_KNOWN_FLAGS)) != 0U)
    {
        return false; /* 拒绝来自更新版本的未知标志 */
    }

    out->brightness = record[9];
    out->timeout_index = record[10];
    out->wrist_wake = ((flags & APP_CONFIG_FLAG_WRIST_WAKE) != 0U);
    out->always_on = ((flags & APP_CONFIG_FLAG_ALWAYS_ON) != 0U);

    return AppConfig_IsValid(out);
}

/* ================ 加载与读取 ================ */

/** @brief 从 EEPROM 加载配置到内部缓存
 *  @return 是否成功加载有效配置记录
 *  @note 只在启动阶段由初始化任务调用，此时还没有其他任务并发访问设置。
 */
bool AppConfig_Load(void)
{
    uint8_t record[APP_CONFIG_RECORD_SIZE];
    AppConfig_t parsed; // 解析后的配置

    /* 先无条件使用默认值，再尝试用有效记录覆盖 */
    AppConfig_LoadDefaults(&s_config);
    s_config_dirty = false;

    /* EEPROM 不可用：本次运行用默认值，稍后尝试写入 */
    if (Eeprom_ReadRecord(APP_CONFIG_RECORD_ADDR, record, sizeof(record)) == false)
    {
        s_config_dirty = true;
        return false;
    }
    /* 无有效记录：用默认值覆盖 */
    if (!AppConfig_ParseRecord(record, &parsed))
    {
        s_config_dirty = true;
        return false;
    }

    /* 有效记录：用解析后的配置覆盖缓存 */
    s_config = parsed;
    return true;
}

/** @brief 取一份当前配置的副本；修改必须走下面的 Set* 接口
 *  @param out 输出配置副本
 *  @note 返回副本而不是内部指针：调用方总是看到一组自洽的字段，
 *        不会因为被 setter 抢占而读到半新半旧的值。
 */
void AppConfig_Get(AppConfig_t *out)
{
    taskENTER_CRITICAL();
    *out = s_config;
    taskEXIT_CRITICAL();
}

/* ================ 设置项修改 ================ */

/** @brief 在临界区内登记一次修改；必须由持有临界区的调用方调用 */
static void AppConfig_MarkDirtyLocked(void)
{
    s_config_dirty = true;
    s_config_dirty_seq++;
}

/** @brief 设置抬腕亮屏开关 */
void AppConfig_SetWristWake(bool enabled)
{
    taskENTER_CRITICAL();
    if (s_config.wrist_wake != enabled)
    {
        s_config.wrist_wake = enabled;
        AppConfig_MarkDirtyLocked();
    }
    taskEXIT_CRITICAL();
}

/** @brief 设置屏幕常亮开关 */
void AppConfig_SetAlwaysOn(bool enabled)
{
    taskENTER_CRITICAL();
    if (s_config.always_on != enabled)
    {
        s_config.always_on = enabled;
        AppConfig_MarkDirtyLocked();
    }
    taskEXIT_CRITICAL();
}

/** @brief 设置亮屏时间档位：越界值忽略，同值不重复置脏 */
void AppConfig_SetTimeoutIndex(uint8_t index)
{
    if (index >= APP_CONFIG_TIMEOUT_COUNT)
    {
        return;
    }

    taskENTER_CRITICAL();
    if (s_config.timeout_index != index)
    {
        s_config.timeout_index = index;
        AppConfig_MarkDirtyLocked();
    }
    taskEXIT_CRITICAL();
}

/** @brief 设置亮度：夹紧到合法范围，同值不重复置脏 */
void AppConfig_SetBrightness(uint8_t percent)
{
    if (percent < APP_CONFIG_BRIGHTNESS_MIN)
    {
        percent = APP_CONFIG_BRIGHTNESS_MIN;
    }
    else if (percent > APP_CONFIG_BRIGHTNESS_MAX)
    {
        percent = APP_CONFIG_BRIGHTNESS_MAX;
    }

    taskENTER_CRITICAL();
    if (s_config.brightness != percent)
    {
        s_config.brightness = percent;
        AppConfig_MarkDirtyLocked();
    }
    taskEXIT_CRITICAL();
}

/* ================ 保存状态与落盘 ================ */

/** @brief 是否有未保存的修改 */
bool AppConfig_IsDirty(void)
{
    bool dirty;

    taskENTER_CRITICAL();
    dirty = s_config_dirty;
    taskEXIT_CRITICAL();

    return dirty;
}

/** @brief 把缓存写入 EEPROM 并回读校验；无修改时直接返回 true
 *  @return true 表示已保存或无需保存
 */
bool AppConfig_Flush(void)
{
    uint8_t record[APP_CONFIG_RECORD_SIZE];
    AppConfig_t snapshot;
    uint32_t seq_before;
    bool dirty;

    taskENTER_CRITICAL();
    snapshot = s_config;
    seq_before = s_config_dirty_seq;
    dirty = s_config_dirty;
    taskEXIT_CRITICAL();

    if (dirty == false)
    {
        return true; /* 没有修改，不产生写操作 */
    }

    AppConfig_BuildRecord(record, &snapshot); /* 用快照构建，不读实时值 */

    /* 写入并回读校验（此处允许被高优先级任务抢占修改内存配置） */
    if (!Eeprom_WriteRecordVerified(APP_CONFIG_RECORD_ADDR, record, sizeof(record)))
    {
        return false;
    }

    /* 比较与清除必须在同一临界区内：否则在比较之后、清除之前到达的修改会被误清 */
    taskENTER_CRITICAL();
    if (s_config_dirty_seq == seq_before)
    {
        s_config_dirty = false;
    }
    taskEXIT_CRITICAL();

    return true;
}

/* ================ 保存请求 ================ */

/** @brief 登记一次尽快落盘请求，由显示任务在离开 Config 页时调用 */
void AppConfig_RequestSave(void)
{
    s_config_save_requested = true;
}

/** @brief 取走保存请求；没有请求时返回 false */
bool AppConfig_TakeSaveRequest(void)
{
    bool requested = s_config_save_requested;
    s_config_save_requested = false;
    return requested;
}

/* ================ 超时档位换算 ================ */

/** @brief 亮屏时间档位对应的毫秒数
 *  @param timeout_index 亮屏时间档位索引，必须为 AppConfig 中合法配置值
 *  @return 亮屏时间毫秒数
 */
uint32_t AppConfig_GetTimeoutMs(uint8_t timeout_index)
{
    return s_config_timeout_seconds[timeout_index] * 1000U;
}
