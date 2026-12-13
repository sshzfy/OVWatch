#ifndef __EEPROM_RECORD_H__
#define __EEPROM_RECORD_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

    /* ================ EEPROM 记录公共工具 ================ */
    /* 所有记录统一采用：[魔数][版本][负载...][CRC16]
     * CRC16 参数：多项式 0x1021，初值 0xFFFF，不反射（CCITT-FALSE）
     */

    uint16_t Eeprom_Crc16(const uint8_t *data, uint16_t length);
    bool Eeprom_RecordHeaderMatches(const uint8_t *record, uint16_t record_len, const uint8_t *magic, uint8_t magic_len, uint8_t version);
    bool Eeprom_RecordCrcMatchesAt(const uint8_t *record, uint16_t record_len, uint16_t crc_offset, uint16_t crc_span);
    void Eeprom_WriteU16(uint8_t *data, uint16_t value);
    uint16_t Eeprom_ReadU16(const uint8_t *data);
    void Eeprom_AppendCrc16At(uint8_t *record, uint16_t record_len, uint16_t crc_offset, uint16_t crc_span);

    /** @brief 写入一条记录并回读比对，确认 EEPROM 内容与预期一致
     *  @param addr 记录在 EEPROM 中的起始地址
     *  @param record 记录缓冲区，长度必须为 len
     *  @param len 记录长度
     *  @return true 表示写入且回读一致
     *  @note 所有持久化模块共用的唯一写入入口，避免各自重复实现写+回读。
     *        本函数不判断记录内容是否合法，调用方先自行校验。
     */
    bool Eeprom_WriteRecordVerified(uint16_t addr, const uint8_t *record, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* __EEPROM_RECORD_H__ */
