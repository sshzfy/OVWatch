#include "task_touch.h"

#include "config.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/* 状态队列只保留最新值，避免显示任务处理过期的触摸坐标。 */
static QueueHandle_t s_state_queue = NULL;   // 触摸状态队列
static QueueHandle_t s_gesture_queue = NULL; // 手势队列
static volatile bool s_touch_ready = false;  // 触摸任务是否初始化完成
static GestureID_t s_last_swipe = NOGESTURE; // 上次滑动手势
static TickType_t s_last_swipe_tick = 0U;    // 上次滑动手势时间戳

/** @brief 判断手势是否属于本阶段支持的四个滑动方向。 */
static bool TaskTouch_IsSwipe(GestureID_t gesture)
{
    return (gesture == UPGLIDE) ||
           (gesture == DOWNGLIDE) ||
           (gesture == LEFTGLIDE) ||
           (gesture == RIGHTGLIDE);
}

/** @brief 把一次触摸采样覆盖写入单槽队列，供 LVGL 输入设备读取。
 *  @param info 触摸采样信息
 *  @param finger_num 当前触摸指数量
 */
static void TaskTouch_PublishState(const CST816_Info_t *info, uint8_t finger_num)
{
    TaskTouch_State_t state;

    if ((s_state_queue == NULL) || (info == NULL))
    {
        return;
    }

    state.X_Pos = (uint16_t)info->X_Pos;
    state.Y_Pos = (uint16_t)info->Y_Pos;
    state.FingerCount = finger_num;

    (void)xQueueOverwrite(s_state_queue, &state); /* 覆盖写入最新状态 */
}

/** @brief 发布滑动手势，并对短时间内的同一手势做去抖。
 *  @param gesture 当前滑动手势
 */
static void TaskTouch_PublishGesture(GestureID_t gesture)
{
    TickType_t now_tick;
    TickType_t elapsed_tick;

    if ((s_gesture_queue == NULL) || (TaskTouch_IsSwipe(gesture) == false))
    {
        return;
    }

    now_tick = xTaskGetTickCount();
    elapsed_tick = now_tick - s_last_swipe_tick;

    /* 对短时间内的同一手势做去抖处理 */
    if ((gesture == s_last_swipe) &&
        (elapsed_tick < pdMS_TO_TICKS(TASK_TOUCH_SWIPE_DEBOUNCE_MS)))
    {
        return;
    }

    s_last_swipe = gesture;                           // 更新上次滑动手势
    s_last_swipe_tick = now_tick;                     // 更新上次滑动手势时间戳
    (void)xQueueOverwrite(s_gesture_queue, &gesture); /* 覆盖写入最新滑动手势 */
}

/** @brief 触摸任务主循环：初始化失败自动重试，成功后持续采样。 */
static void TaskTouch(void *argument)
{
    CST816_Info_t info;  // 触摸采样信息
    GestureID_t gesture; // 当前滑动手势
    uint8_t finger_num;  // 当前触摸指数量

    (void)argument;

    for (;;)
    {
        if (s_touch_ready == false)
        {
            if (Touch_Init() == 0U)
            {
                s_touch_ready = true;
            }
            else
            {
                vTaskDelay(pdMS_TO_TICKS(TASK_TOUCH_RETRY_PERIOD_MS));
                continue;
            }
        }

        /* 读取触摸采样 */
        if (Touch_Read(&info) == 0U)
        {
            gesture = Touch_GetGesture();      // 获取当前滑动手势
            finger_num = Touch_GetFingerNum(); // 获取当前触摸指数量

            TaskTouch_PublishState(&info, finger_num); /* 发布触摸状态 */
            TaskTouch_PublishGesture(gesture);         /* 发布滑动手势 */
        }
        /* 通信失败时主动发布“抬起”状态，避免 LVGL 保持按下。 */
        else
        {
            info.X_Pos = 0U;
            info.Y_Pos = 0U;
            TaskTouch_PublishState(&info, 0U);
        }

        vTaskDelay(pdMS_TO_TICKS(TASK_TOUCH_PERIOD_MS));
    }
}

/** @brief 创建两个单槽队列和触摸任务；队列创建失败时回滚已分配资源。 */
bool TaskTouch_Create(void)
{
    if (s_state_queue != NULL)
    {
        return true;
    }

    s_state_queue = xQueueCreate(1U, sizeof(TaskTouch_State_t));
    s_gesture_queue = xQueueCreate(1U, sizeof(GestureID_t));

    /* 队列创建失败时回滚已分配资源 */
    if ((s_state_queue == NULL) || (s_gesture_queue == NULL))
    {
        if (s_state_queue != NULL)
        {
            vQueueDelete(s_state_queue);
            s_state_queue = NULL;
        }

        if (s_gesture_queue != NULL)
        {
            vQueueDelete(s_gesture_queue);
            s_gesture_queue = NULL;
        }

        return false;
    }

    /* 创建触摸任务，失败时回滚已分配资源。 */
    if (xTaskCreate(TaskTouch, TASK_TOUCH_NAME, TASK_TOUCH_STACK_WORDS, NULL, TASK_TOUCH_PRIORITY, NULL) != pdPASS)
    {
        vQueueDelete(s_state_queue);
        vQueueDelete(s_gesture_queue);
        s_state_queue = NULL;
        s_gesture_queue = NULL;
        return false;
    }

    return true;
}

/** @brief 检查触摸任务是否已初始化。 */
bool TaskTouch_IsReady(void)
{
    return s_touch_ready;
}

/** @brief 非阻塞读取最新触摸快照，供 LVGL 的 read_cb 调用。
 *  @param state 输出参数，用于存储最新触摸状态
 *  @return true 成功读取最新状态，false 无新状态
 */
bool TaskTouch_GetState(TaskTouch_State_t *state)
{
    if ((state == NULL) || (s_state_queue == NULL))
    {
        return false;
    }

    return xQueuePeek(s_state_queue, state, 0U) == pdPASS;
}

/** @brief 消费一次滑动手势；没有事件时返回 NOGESTURE。 */
GestureID_t TaskTouch_ConsumeGesture(void)
{
    GestureID_t gesture = NOGESTURE;

    if (s_gesture_queue == NULL)
    {
        return NOGESTURE;
    }

    if (xQueueReceive(s_gesture_queue, &gesture, 0U) != pdPASS)
    {
        gesture = NOGESTURE;
    }

    return gesture;
}
