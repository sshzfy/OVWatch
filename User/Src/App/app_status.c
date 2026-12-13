#include "app_status.h"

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
