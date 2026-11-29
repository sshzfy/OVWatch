#ifndef __TASK_CONFIG_H__
#define __TASK_CONFIG_H__

/* 硬件初始化任务：唯一调用板级硬件初始化接口的启动任务 */
#define TASK_INIT_STACK_WORDS             512U
#define TASK_INIT_PRIORITY                4U    // 最高优先级，创建完其他任务后再删除自身
#define TASK_INIT_NAME                    "init"
#define TASK_INIT_POWER_SETTLE_MS         100U  // LCD 面板上电/复位前的稳定时间，单位毫秒
#define TASK_INIT_BACKLIGHT_PERCENT       100U  // 初始化完成后的背光亮度
#define TASK_INIT_TOUCH_RETRY_COUNT       3U    // 触摸初始化最多尝试次数
#define TASK_INIT_TOUCH_RETRY_PERIOD_MS   1000U // 触摸初始化重试间隔，单位毫秒
#define TASK_INIT_LCD_ERROR_PERIOD_MS     120U  // LCD 初始化失败时的闪烁周期，单位毫秒
#define TASK_INIT_LCD_ERROR_BRIGHTNESS    20U   // LCD 初始化失败时的背光亮度 20%

/* 显示任务：负责 LVGL 和页面导航，LCD 硬件由初始化任务准备 */
#define TASK_DISPLAY_STACK_WORDS          2048U
#define TASK_DISPLAY_PRIORITY             2U // 高于输入任务：保证 UI 初始化先完成
#define TASK_DISPLAY_NAME                 "display"
#define TASK_DISPLAY_LVGL_MIN_DELAY_MS    5U  // LVGL 最小延迟时间，单位毫秒
#define TASK_DISPLAY_LVGL_MAX_DELAY_MS    30U // LVGL 最大延迟时间，单位毫秒

/* 输入任务：采样触摸等输入源，向显示任务发布状态和事件 */
#define TASK_INPUT_STACK_WORDS            512U
#define TASK_INPUT_PRIORITY               1U // 低于显示任务，避免输入采样饿死 UI
#define TASK_INPUT_NAME                   "input"
#define TASK_INPUT_PERIOD_MS              10U // 输入轮询配置周期，实际受系统节拍影响

/* 环境传感器任务：AHT21 温湿度 */
#define TASK_ENV_STACK_WORDS              256U
#define TASK_ENV_PRIORITY                 1U
#define TASK_ENV_NAME                     "env"
#define TASK_ENV_PERIOD_MS                1000U // TODO: 待实测确定

/* 气压传感器任务：Barometer 气压 */
#define TASK_BAROMETER_STACK_WORDS        256U
#define TASK_BAROMETER_PRIORITY           1U
#define TASK_BAROMETER_NAME               "barometer"
#define TASK_BAROMETER_PERIOD_MS          1000U // TODO: 待实测确定

/* 运动传感器任务：MPU6050 FIFO */
#define TASK_MOTION_STACK_WORDS           256U
#define TASK_MOTION_PRIORITY              1U
#define TASK_MOTION_NAME                  "motion"
#define TASK_MOTION_PERIOD_MS             20U // TODO: 待实测确定

#endif /* __TASK_CONFIG_H__ */
