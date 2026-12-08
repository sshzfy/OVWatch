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

#ifdef __cplusplus
}
#endif

#endif /* __EEPROM_RECORD_H__ */
