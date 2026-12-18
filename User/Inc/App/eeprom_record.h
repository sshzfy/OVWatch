#ifndef __EEPROM_RECORD_H__
#define __EEPROM_RECORD_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

    /* ================ EEPROM 分区表 ================
     * 共享存储服务：不对应单个页面，供 app_config 与 app_touchcal 共用。
     * BL24C02F 共 256 字节，按 16 字节一页划分。每页首部记录带魔数与 CRC，
     * 加载时按魔数识别归属，互不覆盖。新增一组配置时占用下一个空闲页即可，
     * 既有地址永久不变。
     *
     *   0x00 - 0x0F  触摸校准记录   app_touchcal.c 魔术 "TCAL"   版本 1
     *   0x10 - 0x1F  显示配置记录   app_config.c   魔术 "CONFIG" 版本 1
     *   0x20 - 0x2F  预留：运动参数
     *   0x30 - 0x3F  预留：闹钟 / 日程
     *   0x40 - 0xFF  预留
     *
     * 新增记录时：在这里分配地址，并在对应模块头文件里引用本文件的宏。
     */

#define EEPROM_PAGE_SIZE 16U // 一页长度，所有记录按页对齐

#define EEPROM_RECORD_MAX_SIZE EEPROM_PAGE_SIZE // 单条记录的最大长度：与页等长。回读校验在该尺寸的栈缓冲上完成

/* 触摸校准记录 */
#define TOUCH_CAL_RECORD_ADDR 0x00U
#define TOUCH_CAL_RECORD_SIZE EEPROM_PAGE_SIZE

/* 显示设置记录 */
#define APP_CONFIG_RECORD_ADDR 0x10U
#define APP_CONFIG_RECORD_SIZE EEPROM_PAGE_SIZE

    /* ================ EEPROM 记录公共工具 ================ */
    /* 所有记录统一采用：[魔数][版本][负载...][CRC16]
     * CRC16 参数：多项式 0x1021，初值 0xFFFF，不反射（CCITT-FALSE）
     */

    bool Eeprom_RecordHeaderMatches(const uint8_t *record, const uint8_t *magic, uint8_t magic_len, uint8_t version);
    bool Eeprom_RecordCrcMatches(const uint8_t *record, uint16_t crc_offset);
    void Eeprom_WriteU16(uint8_t *data, uint16_t value);
    uint16_t Eeprom_ReadU16(const uint8_t *data);
    void Eeprom_AppendCrc16(uint8_t *record, uint16_t crc_offset);
    bool Eeprom_ReadRecord(uint16_t addr, uint8_t *record, uint16_t len);
    bool Eeprom_WriteRecordVerified(uint16_t addr, const uint8_t *record, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* __EEPROM_RECORD_H__ */
