#ifndef __APP_INFO_H__
#define __APP_INFO_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

    /* ================ 调试功能开关 ================
     * 1 = 启用任务栈占用统计与 Info 页显示（调试用）
     * 0 = 关闭并从固件中剔除相关代码，Info 页隐藏栈占用文本
     */
#define APP_DEBUG_TASK_STACK_USAGE 0U

    /* ================ 系统状态码 ================
     * Info 页“系统状态”行显示最近一次错误码。码值分区约定：
     *   1 ~ 8      启动阶段的资源/任务创建失败（固定码）
     *   30 ~ 39    AHT21 读取   = 30 + Sensor_Status_t
     *   50 ~ 59    AHT21 初始化 = 50 + Sensor_Status_t
     *   70 ~ 79    气压读取     = 70 + Sensor_Status_t
     *   80 ~ 89    气压初始化   = 80 + Sensor_Status_t
     *   100 ~ 129  MPU6050 初始化 = 100 + Sensor_Status_t / MPU_ErrorCode_t
     */
    typedef enum
    {
        APP_STATUS_SENSOR_I2C_INIT = 1U, // SensorI2C_Init 失败
        APP_STATUS_AHT_QUEUE = 2U,       // AHT21 队列创建失败
        APP_STATUS_SENSOR_TASK = 3U,     // 传感器任务创建失败（AHT/气压共用）
        APP_STATUS_BARO_QUEUE = 4U,      // 气压队列创建失败
        APP_STATUS_MOTION_QUEUE = 7U,    // 运动任务队列创建失败
        APP_STATUS_MOTION_TASK = 8U,     // 运动任务创建失败

        APP_STATUS_AHT_READ_BASE = 30U,  // + Sensor_Status_t
        APP_STATUS_AHT_INIT_BASE = 50U,  // + Sensor_Status_t
        APP_STATUS_BARO_READ_BASE = 70U, // + Sensor_Status_t
        APP_STATUS_BARO_INIT_BASE = 80U, // + Sensor_Status_t
        APP_STATUS_MPU_INIT_BASE = 100U, // + Sensor_Status_t / MPU_ErrorCode_t
    } AppStatus_Code_t;

    void AppStatus_Report(uint32_t code);
    uint32_t AppStatus_Get(void);

#if APP_DEBUG_TASK_STACK_USAGE
    /* ================ 任务栈占用百分比 ================ */

#define APP_TASK_STATS_PERCENT_INVALID 0xFFU // 百分比无效值；任务未创建或统计不到时，UI 显示 "--"

    typedef struct
    {
        uint8_t percent_total;    // 总占用百分比
        uint8_t percent_display;  // 显示任务占用百分比
        uint8_t percent_input;    // 输入任务占用百分比
        uint8_t percent_sensor;   // 传感器任务占用百分比
        uint8_t percent_motion;   // 运动任务占用百分比
        uint8_t percent_datasave; // 数据保存任务占用百分比
    } AppTaskStats_t;

    void AppTaskStats_GetStackUsage(AppTaskStats_t *out);
#endif

#ifdef __cplusplus
}
#endif

#endif /* __APP_INFO_H__ */
