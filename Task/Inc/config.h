#ifndef __TASK_CONFIG_H__
#define __TASK_CONFIG_H__

/* 显示任务：负责 LCD、LVGL 和页面导航。 */
#define TASK_DISPLAY_STACK_WORDS          2048U
#define TASK_DISPLAY_PRIORITY             1U
#define TASK_DISPLAY_NAME                 "display"
#define TASK_DISPLAY_ERROR_PERIOD_MS      120U // 错误显示周期，单位毫秒
#define TASK_DISPLAY_ERROR_BRIGHTNESS     20U  // 错误显示背光亮度 20%
#define TASK_DISPLAY_BACKLIGHT_PERCENT    100U // 初始化背光亮度 100%
#define TASK_DISPLAY_LVGL_MIN_DELAY_MS    5U   // LVGL 最小延迟时间，单位毫秒
#define TASK_DISPLAY_LVGL_MAX_DELAY_MS    30U  // LVGL 最大延迟时间，单位毫秒

/* 触摸任务：独占 CST816 和软件 I2C，向显示任务发布触摸快照。 */
#define TASK_TOUCH_STACK_WORDS            512U
#define TASK_TOUCH_PRIORITY               2U    // 高于显示任务，保证触摸采样及时
#define TASK_TOUCH_NAME                   "touch"
#define TASK_TOUCH_PERIOD_MS              10U   // 触摸轮询配置周期，实际受系统节拍影响
#define TASK_TOUCH_RETRY_PERIOD_MS        1000U // 触摸初始化失败后的重试间隔
#define TASK_TOUCH_SWIPE_DEBOUNCE_MS      300U  // 相同滑动手势的去抖时间

#endif /* __TASK_CONFIG_H__ */
