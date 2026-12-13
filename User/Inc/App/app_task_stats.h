#ifndef __APP_TASK_STATS_H__
#define __APP_TASK_STATS_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

#define APP_TASK_STATS_PERCENT_INVALID 0xFFU // 百分比无效值；任务未创建或统计不到时，UI 显示 "--"

    /* ================ 任务栈占用百分比结构体 ================  */
    typedef struct
    {
        uint8_t total;    // 总占用百分比
        uint8_t display;  // 显示任务
        uint8_t input;    // 输入任务
        uint8_t sensor;   // 传感器任务
        uint8_t motion;   // 运动任务
        uint8_t datasave; // 数据保存任务
    } AppTaskStats_t;

    void AppTaskStats_GetStackUsage(AppTaskStats_t *out);

#ifdef __cplusplus
}
#endif

#endif /* __APP_TASK_STATS_H__ */
