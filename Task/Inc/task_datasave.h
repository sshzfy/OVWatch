#ifndef __TASK_DATASAVE_H__
#define __TASK_DATASAVE_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>

/* ================ 后台数据保存任务 ================
 * EEPROM 的唯一写入者。持久化模块只在内存里置待写标志，
 * 由本任务在空闲时统一落盘，避免显示任务被 I2C 写周期阻塞。
 *
 * 新增持久化数据时：
 *   1. 模块提供 bool Xxx_Flush(void)，干净时立即返回 true；
 *   2. 在 task_datasave.c 的 s_flush_items 表中追加一项；
 *   3. 数据变化处调用 TaskDatasave_Request()。
 */

    bool TaskDatasave_Create(void);

    /** @brief 请求后台任务尽快落盘；可在任意任务上下文调用 */
    void TaskDatasave_Request(void);

    /** @brief 执行一轮落盘，供任务循环与主机测试使用 */
    void TaskDatasave_RunOnce(void);

    /** @brief 当前是否还有待写入的数据 */
    bool TaskDatasave_IsPending(void);

#ifdef __cplusplus
}
#endif

#endif /* __TASK_DATASAVE_H__ */
