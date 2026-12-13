#ifndef __EEPROM_MAP_H__
#define __EEPROM_MAP_H__

/* ================ EEPROM 分区表 ================
 * BL24C02F 共 256 字节，按 16 字节一页划分。每页首部记录带魔数与 CRC，
 * 加载时按魔数识别归属，互不覆盖。新增一组配置时占用下一个空闲页即可，
 * 既有地址永久不变。
 *
 *   0x00 - 0x0F  触摸校准记录   touch_cal.c    魔术 "TCAL"   版本 1
 *   0x10 - 0x1F  显示设置记录   app_settings.c 魔术 "CONFIG" 版本 1
 *   0x20 - 0x2F  预留：运动参数
 *   0x30 - 0x3F  预留：闹钟 / 日程
 *   0x40 - 0xFF  预留
 *
 * 新增记录时：在这里分配地址，并在对应模块头文件里引用本文件的宏。
 */

#ifdef __cplusplus
extern "C"
{
#endif

#define EEPROM_PAGE_SIZE 16U // 一页长度，所有记录按页对齐

#define EEPROM_RECORD_MAX_SIZE EEPROM_PAGE_SIZE // 单条记录的最大长度：与页等长。回读校验在该尺寸的栈缓冲上完成

/* 触摸校准记录 */
#define TOUCH_CAL_RECORD_ADDR 0x00U
#define TOUCH_CAL_RECORD_SIZE EEPROM_PAGE_SIZE

/* 显示设置记录 */
#define APP_SETTINGS_RECORD_ADDR 0x10U
#define APP_SETTINGS_RECORD_SIZE EEPROM_PAGE_SIZE

#ifdef __cplusplus
}
#endif

#endif /* __EEPROM_MAP_H__ */
