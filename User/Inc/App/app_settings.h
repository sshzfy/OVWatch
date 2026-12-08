#ifndef __APP_SETTINGS_H__
#define __APP_SETTINGS_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

/* ================ EEPROM 分区表 ================
 * BL24C02F 共 256 字节，按 16 字节一页划分。每页首部记录带魔数与 CRC，
 * 加载时按魔数识别归属，互不覆盖。新增一组配置时占用下一个空闲页即可，
 * 既有地址永久不变。
 *
 *   0x00 - 0x0F  触摸校准记录（touch_cal.c）
 *   0x10 - 0x1F  显示设置记录（本模块）
 *   0x20 - 0x2F  预留：运动参数
 *   0x30 - 0x3F  预留：闹钟 / 日程
 *   0x40 - 0xFF  预留
 */
#define APP_SETTINGS_RECORD_ADDR 0x10U // 显示设置记录起始地址
#define APP_SETTINGS_RECORD_SIZE 16U   // 记录长度，一页

#define APP_SETTINGS_BRIGHTNESS_MIN 10U  // 亮度下限：0% 会与熄屏混淆
#define APP_SETTINGS_BRIGHTNESS_MAX 100U // 亮度上限
#define APP_SETTINGS_TIMEOUT_COUNT 5U    // 亮屏时间档位数量

    /* ================ 运行期配置 ================ */
    typedef struct
    {
        uint8_t brightness;    // 屏幕亮度百分比，10-100
        uint8_t timeout_index; // 亮屏时间档位索引，0-4 对应 5/10/15/30/60 秒
        bool wrist_wake;       // 抬腕亮屏开关（运动判定接入后消费）
        bool always_on;        // 屏幕常亮
    } AppSettings_t;

    void AppSettings_LoadDefaults(AppSettings_t *settings);
    bool AppSettings_Load(void);
    AppSettings_t *AppSettings_Get(void);
    void AppSettings_MarkDirty(void);
    bool AppSettings_IsDirty(void);
    bool AppSettings_Flush(void);
    uint32_t AppSettings_GetTimeoutMs(uint8_t timeout_index);

#ifdef __cplusplus
}
#endif

#endif /* __APP_SETTINGS_H__ */
