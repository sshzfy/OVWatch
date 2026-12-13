#include "task_datasave.h"

#include "app_settings.h"
#include "config.h"
#include "touch_cal.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stdint.h>

/* 写入失败后的退避时间：避免 EEPROM 或 I2C 持续异常时每轮都重试 */
#define TASK_DATASAVE_RETRY_DELAY_MS 1000U

/* 空闲时的兜底轮询周期：防止某处忘记调用 Request 导致数据永不落盘。
 * 1 秒只是唤醒检查一次内存标志，不产生 I2C 事务。 */
#define TASK_DATASAVE_POLL_MS 1000U

/* 待落盘项：每一项都是幂等的，干净时立即返回 true */
typedef bool (*TaskDatasave_FlushFn_t)(void);

static const TaskDatasave_FlushFn_t s_flush_items[] =
    {
        AppSettings_Flush,
        TouchCal_Flush,
};

#define TASK_DATASAVE_ITEM_COUNT (sizeof(s_flush_items) / sizeof(s_flush_items[0]))

static TaskHandle_t s_datasave_task = NULL; // 任务句柄，用于按需唤醒
static TickType_t s_retry_block_until = 0;  // 退避截止时间

/** @brief 尝试写入所有待落盘项
 *  @return true 表示本轮全部成功
 */
static bool TaskDatasave_FlushAll(void)
{
    bool all_ok = true;

    for (uint32_t i = 0U; i < TASK_DATASAVE_ITEM_COUNT; i++)
    {
        if (s_flush_items[i]() == false)
        {
            all_ok = false; /* 继续尝试其余项，单项失败不阻塞其他数据 */
        }
    }

    return all_ok;
}

/** @brief 执行一轮落盘，供任务循环与主机测试使用
 *  @note 处于退避期时直接返回，不产生任何写操作。
 */
void TaskDatasave_RunOnce(void)
{
    TickType_t now = xTaskGetTickCount();

    if ((int32_t)(s_retry_block_until - now) > 0)
    {
        return; /* 退避期内不重试 */
    }

    if (TaskDatasave_FlushAll() == false)
    {
        /* 失败后进入退避，期间不再写，避免刷坏 EEPROM 或占用总线 */
        s_retry_block_until = now + pdMS_TO_TICKS(TASK_DATASAVE_RETRY_DELAY_MS);
    }
}

/** @brief 当前是否还有待写入的数据 */
bool TaskDatasave_IsPending(void)
{
    /* 各 Flush 实现都会在干净时立即返回 true，
     * 这里只看它们是否还有工作，不触发实际写入 */
    if (AppSettings_IsDirty() == true)
    {
        return true;
    }
    if (TouchCal_IsSavePending() == true)
    {
        return true;
    }

    return false;
}

/** @brief 后台保存任务：等待通知或兜底周期后落盘 */
static void TaskDatasave(void *pvParameters)
{
    TickType_t wait_ticks;
    TickType_t now;

    (void)pvParameters;

    for (;;)
    {
        now = xTaskGetTickCount();

        if ((int32_t)(s_retry_block_until - now) > 0)
        {
            /* 退避期内只等到期，忽略早到的通知 */
            wait_ticks = s_retry_block_until - now;
        }
        else if (TaskDatasave_IsPending() == true)
        {
            /* 有数据待写但没收到通知（某处忘了调用 Request），立即处理 */
            wait_ticks = 0U;
        }
        else
        {
            /* 空闲时定期醒来检查，作为漏发通知的兜底 */
            wait_ticks = pdMS_TO_TICKS(TASK_DATASAVE_POLL_MS);
        }

        (void)ulTaskNotifyTake(pdTRUE, wait_ticks);
        TaskDatasave_RunOnce();
    }
}

/** @brief 请求后台任务尽快落盘；可在任意任务上下文调用 */
void TaskDatasave_Request(void)
{
    if (s_datasave_task != NULL)
    {
        (void)xTaskNotifyGive(s_datasave_task);
    }
}

bool TaskDatasave_Create(void)
{
    if (s_datasave_task != NULL)
    {
        return true;
    }

    if (xTaskCreate(TaskDatasave, TASK_DATASAVE_NAME, TASK_DATASAVE_STACK_WORDS, NULL,
                    TASK_DATASAVE_PRIORITY, &s_datasave_task) != pdPASS)
    {
        s_datasave_task = NULL;
        return false;
    }

    /* 首次启动时 EEPROM 可能为空，加载阶段已把默认值置脏；
     * 这里主动请求一次，避免默认值要等到用户操作才落盘 */
    TaskDatasave_Request();

    return true;
}
