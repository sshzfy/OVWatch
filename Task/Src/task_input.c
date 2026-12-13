#include "task_input.h"

#include "config.h"
#include "touch.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/* 状态队列只保留最新值，避免显示任务处理过期的触摸坐标 */
static QueueHandle_t s_input_touch_queue = NULL;   // 输入任务触摸状态队列
static QueueHandle_t s_input_gesture_queue = NULL; // 输入任务手势事件队列

/** @brief 把一次触摸采样覆盖写入单槽队列，供 LVGL 输入设备读取
 *  @param touch_info 触摸采样信息
 *  @param finger_count 当前触摸指数量
 */
static void TaskInput_PublishTouchState(const CST816_Info_t *touch_info, uint8_t finger_count)
{
    TaskInput_TouchState_t touch_state;

    if ((s_input_touch_queue == NULL) || (touch_info == NULL))
    {
        return;
    }

    touch_state.x_position = (uint16_t)touch_info->X_Pos;
    touch_state.y_position = (uint16_t)touch_info->Y_Pos;
    touch_state.finger_count = finger_count;

    (void)xQueueOverwrite(s_input_touch_queue, &touch_state); /* 覆盖写入最新状态 */
}

/** @brief 发布滑动手势；门控已在 touch.c 内部完成 */
static void TaskInput_PublishGesture(GestureID_t gesture_id)
{
    if ((s_input_gesture_queue == NULL) || (gesture_id == NOGESTURE))
    {
        return;
    }

    (void)xQueueOverwrite(s_input_gesture_queue, &gesture_id);
}

/** @brief 输入任务主循环 */
static void TaskInput(void *pvParameters)
{
    CST816_Info_t touch_info; // 触摸采样信息
    GestureID_t gesture_id;   // 当前滑动手势
    uint8_t finger_count;     // 当前触摸指数量

    (void)pvParameters;

    for (;;)
    {
        /* 读取触摸采样 */
        if (Touch_Read(&touch_info) == SENSOR_OK)
        {
            gesture_id = Touch_GetGesture();     // 获取当前滑动手势
            finger_count = Touch_GetFingerNum(); // 获取当前触摸指数量

            TaskInput_PublishTouchState(&touch_info, finger_count); /* 发布触摸状态 */
            TaskInput_PublishGesture(gesture_id);                   /* 发布滑动手势 */
        }
        /* 通信失败时主动发布“抬起”状态，避免 LVGL 保持按下 */
        else
        {
            touch_info.X_Pos = 0U;
            touch_info.Y_Pos = 0U;
            TaskInput_PublishTouchState(&touch_info, 0U);
        }

        vTaskDelay(pdMS_TO_TICKS(TASK_INPUT_PERIOD_MS));
    }
}

/** @brief 创建输入任务队列和任务；当前队列承载触摸状态与手势 */
bool TaskInput_Create(void)
{
    if (s_input_touch_queue != NULL)
    {
        return true;
    }

    s_input_touch_queue = xQueueCreate(1U, sizeof(TaskInput_TouchState_t));
    s_input_gesture_queue = xQueueCreate(1U, sizeof(GestureID_t));

    /* 队列创建失败时回滚已分配资源 */
    if ((s_input_touch_queue == NULL) || (s_input_gesture_queue == NULL))
    {
        if (s_input_touch_queue != NULL)
        {
            vQueueDelete(s_input_touch_queue);
            s_input_touch_queue = NULL;
        }

        if (s_input_gesture_queue != NULL)
        {
            vQueueDelete(s_input_gesture_queue);
            s_input_gesture_queue = NULL;
        }

        return false;
    }

    /* 创建输入任务，失败时回滚已分配资源 */
    if (xTaskCreate(TaskInput, TASK_INPUT_NAME, TASK_INPUT_STACK_WORDS, NULL, TASK_INPUT_PRIORITY, NULL) != pdPASS)
    {
        vQueueDelete(s_input_touch_queue);
        vQueueDelete(s_input_gesture_queue);
        s_input_touch_queue = NULL;
        s_input_gesture_queue = NULL;
        return false;
    }

    return true;
}

/** @brief 非阻塞读取最新触摸快照，供 LVGL 的 read_cb 调用
 *  @param touch_state 输出参数，用于存储最新触摸状态
 *  @return true 成功读取最新状态，false 无新状态
 */
bool TaskInput_GetTouchState(TaskInput_TouchState_t *touch_state)
{
    if ((touch_state == NULL) || (s_input_touch_queue == NULL))
    {
        return false;
    }

    return xQueuePeek(s_input_touch_queue, touch_state, 0U) == pdPASS;
}

/** @brief 消费一次滑动手势；没有事件时返回 NOGESTURE */
GestureID_t TaskInput_ConsumeGesture(void)
{
    GestureID_t gesture_id = NOGESTURE;

    if (s_input_gesture_queue == NULL)
    {
        return NOGESTURE;
    }

    if (xQueueReceive(s_input_gesture_queue, &gesture_id, 0U) != pdPASS)
    {
        gesture_id = NOGESTURE;
    }

    return gesture_id;
}
