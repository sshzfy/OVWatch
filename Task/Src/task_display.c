#include "task_display.h"

#include "app_display.h"
#include "config.h"
#include "lv_port_indev.h"
#include "task_datasave.h"
#include "task_input.h"
#include "task_sensor.h"
#include "app_touchcal.h"
#include "ui_navigation.h"
#include "ui_home_view.h"
#include "ui_sensor_view.h"
#include "ui_config_view.h"

#include "lvgl/lvgl.h"

#include "FreeRTOS.h"
#include "task.h"

/* ================ 任务循环 ================ */

/**
 * @brief 运行一次 LVGL 定时器处理，并限制任务休眠时间
 * @return uint32_t LVGL 延迟时间，单位毫秒
 */
static uint32_t TaskDisplay_GetLvglDelay(void)
{
    uint32_t delay_ms = lv_timer_handler();

    if (delay_ms < TASK_DISPLAY_LVGL_MIN_DELAY_MS)
    {
        delay_ms = TASK_DISPLAY_LVGL_MIN_DELAY_MS;
    }
    else if (delay_ms > TASK_DISPLAY_LVGL_MAX_DELAY_MS)
    {
        delay_ms = TASK_DISPLAY_LVGL_MAX_DELAY_MS;
    }

    return delay_ms;
}

/** @brief 显示任务，只负责 LVGL 主循环、页面导航和滑动手势处理 */
static void TaskDisplay(void *pvParameters)
{
    uint32_t lvgl_delay_ms;
    GestureID_t gesture_id;
    TaskSensor_Environment_t environment_data;
    TaskSensor_Barometer_t barometer_data;
    TaskInput_TouchState_t touch_state;
    bool touch_pressed;

    (void)pvParameters;

    for (;;)
    {
        /* 熄屏/唤醒状态机：必须先于手势处理，保证唤醒触摸不穿透到控件 */
        touch_pressed = (TaskInput_GetTouchState(&touch_state) == true) &&
                        (touch_state.finger_count != 0U) && (touch_state.finger_count != 0xFFU);

        if (AppDisplay_Tick(touch_pressed) == true)
        {
            lv_port_indev_cancel_press();
        }

        /* 先消费手势；仅在手势真的会切页时取消按压（避免误触发点击事件） */
        gesture_id = TaskInput_ConsumeGesture();
        if (AppDisplay_ShouldIgnoreGesture() == true)
        {
            gesture_id = NOGESTURE; // 唤醒接触期间的手势一律丢弃
        }
        if ((gesture_id != NOGESTURE) && (TouchCal_IsActive() == false))
        {
            /* 当前按压对象是滑块时把手势留给滑块，不进入页面导航 */
            if (lv_port_indev_slider_drag_active() == false)
            {
                /* 返回 true 表示已切页；此时取消 LVGL 按压状态 */
                if (UiNavigation_HandleGesture(gesture_id) == true)
                {
                    lv_port_indev_cancel_press();
                }
            }
        }

        /* 仅显示任务访问 LVGL；温湿度和气压分别消费、分别刷新 */
        if (TaskSensor_ConsumeEnvironment(&environment_data) == true)
        {
            UiHomeView_UpdateTemperatureHumidity(environment_data.temperature, environment_data.humidity);
            UiSensorView_UpdateTemperatureHumidity(environment_data.temperature, environment_data.humidity);
        }
        if (TaskSensor_ConsumeBarometer(&barometer_data) == true)
        {
            UiSensorView_UpdateBarometer(barometer_data.pressure_pa);
        }

        /* 页面状态机：处理状态迁移与延迟回收，只驱动当前页的 on_tick（Home 时间 / Info 状态） */
        UiNavigation_Tick();

        lvgl_delay_ms = TaskDisplay_GetLvglDelay(); // 获取 LVGL 延迟时间

        /* 页面层只登记"离开设置页"保存请求，由显示任务统一转成后台保存请求 */
        if (UiConfigView_TakeSaveRequest() == true)
        {
            TaskDatasave_Request();
        }

        vTaskDelay(pdMS_TO_TICKS(lvgl_delay_ms));
    }
}

/* ================ 对外接口 ================ */

/** @brief 创建显示任务；返回 false 表示 FreeRTOS 堆空间不足 */
bool TaskDisplay_Create(void)
{
    return xTaskCreate(TaskDisplay, TASK_DISPLAY_NAME, TASK_DISPLAY_STACK_WORDS, NULL, TASK_DISPLAY_PRIORITY, NULL) == pdPASS;
}
