#ifndef TASK_CONFIG_H
#define TASK_CONFIG_H


/* Display task */
#define TASK_DISPLAY_STACK_WORDS          2048U
#define TASK_DISPLAY_PRIORITY             1U
#define TASK_DISPLAY_NAME                 "display"
#define TASK_DISPLAY_ERROR_PERIOD_MS      120U // 错误显示周期，单位毫秒
#define TASK_DISPLAY_ERROR_BRIGHTNESS     20U  // 错误显示背光亮度 20%
#define TASK_DISPLAY_BACKLIGHT_PERCENT    100U // 初始化背光亮度 100%
#define TASK_DISPLAY_LVGL_MIN_DELAY_MS    5U   // LVGL 最小延迟时间，单位毫秒
#define TASK_DISPLAY_LVGL_MAX_DELAY_MS    30U  // LVGL 最大延迟时间，单位毫秒

/* Touch task: owns CST816 polling and publishes pointer/gesture snapshots. */
#define TASK_TOUCH_STACK_WORDS            512U
#define TASK_TOUCH_PRIORITY               2U
#define TASK_TOUCH_NAME                   "touch"
#define TASK_TOUCH_PERIOD_MS              10U
#define TASK_TOUCH_RETRY_PERIOD_MS        1000U
#define TASK_TOUCH_SWIPE_DEBOUNCE_MS      300U

#endif /* TASK_CONFIG_H */
