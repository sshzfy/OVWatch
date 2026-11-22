#ifndef __TASK_TOUCH_H__
#define __TASK_TOUCH_H__

#include <stdbool.h>
#include <stdint.h>

#include "touch.h"

#ifdef __cplusplus
extern "C"
{
#endif

    /* ================ 触摸任务发布给显示任务的最新状态快照 ================ */
    typedef struct
    {
        uint16_t X_Pos;      // CST816 原始 X 坐标
        uint16_t Y_Pos;      // CST816 原始 Y 坐标
        uint8_t FingerCount; // 手指数量，0/0xFF 通常表示无触摸
    } TaskTouch_State_t;

    bool TaskTouch_Create(void);
    bool TaskTouch_IsReady(void);
    bool TaskTouch_GetState(TaskTouch_State_t *state);
    GestureID_t TaskTouch_ConsumeGesture(void);

#ifdef __cplusplus
}
#endif

#endif /* __TASK_TOUCH_H__ */
