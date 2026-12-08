#include "task_display.h"

#include "config.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "task_input.h"
#include "task_sensor.h"
#include "touch.h"
#include "touch_cal.h"
#include "ui_TouchCal.h"
#include "ui.h"
#include "ui_debug.h"
#include "ui_navigation.h"
#include "ui_view.h"

#include "FreeRTOS.h"
#include "task.h"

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

/** @brief 显示任务，负责 LVGL、页面导航和滑动手势处理 */
static void TaskDisplay(void *pvParameters)
{
    TickType_t last_tick_count;
    TickType_t current_tick_count;
    uint32_t lvgl_delay_ms;
    GestureID_t gesture_id;
    AHT_Data_t environment_data;
    SPL06_Data_t barometer_data;
    TaskInput_TouchState_t touch_state;
    bool touch_pressed;
    bool cal_loaded;

    (void)pvParameters;

    /* 初始化 LVGL、显示移植层、首页和页面路由器 */
    lv_init();
    lv_port_disp_init();
    ui_init();
    UiNavigation_Init();
    UiConfigView_Init();
    cal_loaded = TouchCal_Load();
    /* 首页初始化完成后立即刷新，减少上电黑屏时间 */
    lv_refr_now(NULL);
    /* 注册 LVGL 输入设备 */
    lv_port_indev_init();
    if (cal_loaded == false)
    {
        (void)UiTouchCalView_Start();
    }

    last_tick_count = xTaskGetTickCount();

    /* 主循环 */
    for (;;)
    {
        current_tick_count = xTaskGetTickCount();
        if (current_tick_count != last_tick_count)
        {
            lv_tick_inc((uint32_t)(current_tick_count - last_tick_count) * (uint32_t)portTICK_PERIOD_MS); /* 更新 LVGL 时间戳增量 */
            last_tick_count = current_tick_count;
        }

        /* 熄屏/唤醒状态机：必须先于手势处理，保证唤醒触摸不穿透到控件 */
        touch_pressed = (TaskInput_GetTouchState(&touch_state) == true) &&
                        (touch_state.finger_count != 0U) && (touch_state.finger_count != 0xFFU);

        if (UiConfigView_Tick(touch_pressed) == true)
        {
            lv_port_indev_cancel_press();
        }

        /* 先消费手势并判断是否切换页面，切换页面前取消按压状态（避免点击事件） */
        gesture_id = TaskInput_ConsumeGesture();
        if (UiConfigView_ShouldIgnoreGesture() == true)
        {
            gesture_id = NOGESTURE; /* 唤醒接触期间的手势一律丢弃 */
        }
        if ((gesture_id != NOGESTURE) && (TouchCal_IsActive() == false))
        {
            /* 当前激活的对象是滑块时，取消按压状态 */
            if (lv_port_indev_slider_drag_active() == false)
            {
                if (UiNavigation_GestureChangesPage(gesture_id) == true)
                {
                    lv_port_indev_cancel_press();
                }

                UiNavigation_HandleGesture(gesture_id); /* 处理手势，更新导航状态 */
            }
        }

        /* 仅显示任务访问 LVGL；温湿度和气压分别消费、分别刷新 */
        if (TaskSensor_ConsumeEnvironment(&environment_data) == true)
        {
            UiDebug_ReportError(40U);
            UiSensorView_UpdateTemperatureHumidity(environment_data.temperature, environment_data.humidity);
            UiDebug_ReportError(41U);
        }
        if (TaskSensor_ConsumeBarometer(&barometer_data) == true)
        {
            UiDebug_ReportError(42U);
            UiSensorView_UpdateBarometer(barometer_data.pressure_comp);
            UiDebug_ReportError(43U);
        }

        /* 更新日期时间 */
        UiHomeView_UpdateTime();

        /* 诊断上报只由显示任务消费，避免其他任务直接操作 LVGL */
        UiDebug_Process();

        lvgl_delay_ms = TaskDisplay_GetLvglDelay(); // 获取 LVGL 延迟时间

        vTaskDelay(pdMS_TO_TICKS(lvgl_delay_ms));
    }
}

/** @brief 创建显示任务；返回 false 表示 FreeRTOS 堆空间不足 */
bool TaskDisplay_Create(void)
{
    return xTaskCreate(TaskDisplay, TASK_DISPLAY_NAME, TASK_DISPLAY_STACK_WORDS, NULL, TASK_DISPLAY_PRIORITY, NULL) == pdPASS;
}
