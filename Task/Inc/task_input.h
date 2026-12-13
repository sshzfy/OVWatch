#ifndef __TASK_INPUT_H__
#define __TASK_INPUT_H__

#include <stdbool.h>
#include <stdint.h>

#include "input_types.h"

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 输入任务发布给显示任务的最新触摸状态快照 ================ */
    typedef struct
    {
        uint16_t x_position;  // CST816 原始 X 坐标
        uint16_t y_position;  // CST816 原始 Y 坐标
        uint8_t finger_count; // 手指数量，0/0xFF 通常表示无触摸
    } TaskInput_TouchState_t;

    bool TaskInput_Create(void);
    bool TaskInput_GetTouchState(TaskInput_TouchState_t *touch_state);
    GestureID_t TaskInput_ConsumeGesture(void);

#ifdef __cplusplus
}
#endif

#endif /* __TASK_INPUT_H__ */
