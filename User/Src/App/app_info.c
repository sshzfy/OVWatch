#include "app_info.h"

#if APP_DEBUG_TASK_STACK_USAGE
#include "config.h"
#include "FreeRTOS.h"
#include "task.h"

#include <stdbool.h>
#include <string.h>
#endif

/* ================ 系统状态码 ================ */

static volatile uint32_t s_error_code = 0U;

/** @brief 上报系统状态码；0 表示恢复正常
 *  @param code 状态码
 *  @note 任意普通任务可调用，只保留最后一次写入的值
 */
void AppStatus_Report(uint32_t code)
{
    s_error_code = code;
}

/** @brief 读取当前系统状态码；0 表示正常
 *  @return 状态码
 *  @note 供显示任务刷新 Info 页使用
 */
uint32_t AppStatus_Get(void)
{
    return s_error_code;
}

#if APP_DEBUG_TASK_STACK_USAGE

/* ================ 任务栈占用百分比 ================ */

#define APP_TASK_STATS_PERIOD_MS 1000U     // 刷新周期
#define APP_TASK_STATS_MAX_TASKS 12U       // 当前任务数远小于此值，留扩展余量
#define APP_TASK_STATS_HWM_INVALID 0xFFFFU // 找不到任务时的栈余量哨兵

static TaskStatus_t s_task_status[APP_TASK_STATS_MAX_TASKS]; // 任务状态数组
static AppTaskStats_t s_cached =
    {
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
        APP_TASK_STATS_PERCENT_INVALID,
};
static TickType_t s_last_update_tick = 0U; // 上次刷新时间戳
static bool s_cache_valid = false;         // 缓存是否有效

/** @brief 在系统任务表中按名字查找栈余量；找不到返回哨兵值
 *  @param status 系统任务状态数组
 *  @param count 任务状态数组元素个数
 *  @param name 任务名
 *  @return 任务栈余量，单位：word；找不到返回哨兵值
 */
static uint16_t AppTaskStats_Find(const TaskStatus_t *status, UBaseType_t count, const char *name)
{
    for (UBaseType_t i = 0U; i < count; i++)
    {
        if (strcmp(status[i].pcTaskName, name) == 0)
        {
            return (uint16_t)status[i].usStackHighWaterMark;
        }
    }

    return APP_TASK_STATS_HWM_INVALID;
}

/** @brief 把“配置栈大小 - 最小剩余栈”换算成占用百分比
 *  @param stack_words 配置栈大小
 *  @param hwm_words 最小剩余栈
 *  @return 占用百分比，单位：%
 */
static uint8_t AppTaskStats_UsagePercent(uint16_t stack_words, uint16_t hwm_words)
{
    uint32_t used_words;

    if (hwm_words == APP_TASK_STATS_HWM_INVALID)
    {
        return APP_TASK_STATS_PERCENT_INVALID;
    }
    used_words = (hwm_words < stack_words) ? (uint32_t)(stack_words - hwm_words) : 0U;

    return (uint8_t)((used_words * 100U) / stack_words);
}

/** @brief 计算一个任务的百分比，并累加有效任务的已用栈和总栈大小
 *  @param status 系统任务状态数组
 *  @param count 任务状态数组元素个数
 *  @param name 任务名
 *  @param stack_words 配置栈大小
 *  @param percent 输出百分比，不能为 NULL
 *  @param used_sum 输出已用栈大小，不能为 NULL
 *  @param size_sum 输出已统计任务的栈大小之和，不能为 NULL
 */
static void AppTaskStats_UpdateItem(const TaskStatus_t *status, UBaseType_t count,
                                    const char *name, uint16_t stack_words,
                                    uint8_t *percent, uint32_t *used_sum, uint32_t *size_sum)
{
    uint16_t hwm_words = AppTaskStats_Find(status, count, name);

    *percent = AppTaskStats_UsagePercent(stack_words, hwm_words);
    if (*percent != APP_TASK_STATS_PERCENT_INVALID)
    {
        *used_sum += (hwm_words < stack_words) ? (uint32_t)(stack_words - hwm_words) : 0U;
        *size_sum += stack_words;
    }
}

/** @brief 取最近一次任务栈占用百分比
 *  @param out 输出结构体
 *  @note 内部最多每秒刷新一次；只应由显示任务调用。
 *        依赖 FreeRTOSConfig.h 的 configUSE_TRACE_FACILITY = 1。
 */
void AppTaskStats_GetStackUsage(AppTaskStats_t *out)
{
    TickType_t now;
    UBaseType_t count;

    now = xTaskGetTickCount();
    if ((s_cache_valid == false) ||
        ((TickType_t)(now - s_last_update_tick) >= pdMS_TO_TICKS(APP_TASK_STATS_PERIOD_MS)))
    {
        count = uxTaskGetSystemState(s_task_status, APP_TASK_STATS_MAX_TASKS, NULL);
        if (count > 0U)
        {
            uint32_t used_sum = 0U;
            uint32_t size_sum = 0U;

            AppTaskStats_UpdateItem(s_task_status, count, TASK_DISPLAY_NAME,
                                    (uint16_t)TASK_DISPLAY_STACK_WORDS, &s_cached.percent_display, &used_sum, &size_sum);
            AppTaskStats_UpdateItem(s_task_status, count, TASK_INPUT_NAME,
                                    (uint16_t)TASK_INPUT_STACK_WORDS, &s_cached.percent_input, &used_sum, &size_sum);
            AppTaskStats_UpdateItem(s_task_status, count, TASK_SENSOR_NAME,
                                    (uint16_t)TASK_SENSOR_STACK_WORDS, &s_cached.percent_sensor, &used_sum, &size_sum);
            AppTaskStats_UpdateItem(s_task_status, count, TASK_MOTION_NAME,
                                    (uint16_t)TASK_MOTION_STACK_WORDS, &s_cached.percent_motion, &used_sum, &size_sum);
            AppTaskStats_UpdateItem(s_task_status, count, TASK_DATASAVE_NAME,
                                    (uint16_t)TASK_DATASAVE_STACK_WORDS, &s_cached.percent_datasave, &used_sum, &size_sum);

            s_cached.percent_total = (size_sum > 0U)
                                         ? (uint8_t)((used_sum * 100U) / size_sum)
                                         : APP_TASK_STATS_PERCENT_INVALID;
            s_cache_valid = true;
        }
        s_last_update_tick = now;
    }

    *out = s_cached;
}
#endif
