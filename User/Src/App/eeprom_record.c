#include "eeprom_record.h"

#include "bl24c02f.h"
#include "eeprom_map.h"

#include <string.h>

/** @brief 计算 CRC16（CCITT-FALSE：poly=0x1021, init=0xFFFF, 不反射）
 *  @param data 数据指针
 *  @param length 字节数
 *  @return 16 位校验值
 */
uint16_t Eeprom_Crc16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = 0xFFFFU;

    if (data == NULL)
    {
        return crc;
    }

    for (uint16_t i = 0U; i < length; i++)
    {
        crc ^= (uint16_t)data[i] << 8;
        for (uint8_t bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 0x8000U) != 0U)
            {
                crc = (uint16_t)((crc << 1) ^ 0x1021U);
            }
            else
            {
                crc = (uint16_t)(crc << 1);
            }
        }
    }

    return crc;
}

/** @brief 判断记录头（魔数 + 版本）是否匹配
 *  @param record 记录缓冲区
 *  @param record_len 记录总长度（用于边界保护）
 *  @param magic 魔数字节串
 *  @param magic_len 魔数长度
 *  @param version 期望的版本号
 *  @return true 表示头部匹配
 */
bool Eeprom_RecordHeaderMatches(const uint8_t *record, uint16_t record_len, const uint8_t *magic, uint8_t magic_len, uint8_t version)
{
    if ((record == NULL) || (magic == NULL))
    {
        return false;
    }
    if ((uint16_t)(magic_len + 1U) > record_len)
    {
        return false;
    }
    if (memcmp(&record[0], magic, magic_len) != 0)
    {
        return false;
    }

    return record[magic_len] == version;
}

/** @brief 校验记录中指定位置的 CRC16
 *  @param record 记录缓冲区
 *  @param record_len 记录总长度
 *  @param crc_offset CRC 字段在记录中的偏移
 *  @param crc_span CRC 覆盖的字节数（必须等于 crc_offset）
 *  @return true 表示 CRC 一致
 */
bool Eeprom_RecordCrcMatchesAt(const uint8_t *record, uint16_t record_len, uint16_t crc_offset, uint16_t crc_span)
{
    uint16_t crc_expected;
    uint16_t crc_actual;

    if ((record == NULL) || (crc_offset < crc_span))
    {
        return false;
    }
    if ((uint32_t)crc_offset + 2U > record_len)
    {
        return false;
    }

    crc_expected = Eeprom_ReadU16(&record[crc_offset]);
    crc_actual = Eeprom_Crc16(record, crc_span);

    return crc_expected == crc_actual;
}

/** @brief 向记录缓冲区写入 16 位小端值 */
void Eeprom_WriteU16(uint8_t *data, uint16_t value)
{
    if (data == NULL)
    {
        return;
    }

    data[0] = (uint8_t)(value & 0xFFU);
    data[1] = (uint8_t)(value >> 8);
}

/** @brief 从记录缓冲区读取 16 位小端值 */
uint16_t Eeprom_ReadU16(const uint8_t *data)
{
    if (data == NULL)
    {
        return 0U;
    }

    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
}

/** @brief 在记录的 crc_offset 处写入覆盖前 crc_span 字节的 CRC16
 *  @param record 记录缓冲区
 *  @param record_len 记录总长度（用于边界检查）
 *  @param crc_offset CRC 字段偏移
 *  @param crc_span CRC 覆盖字节数
 */
void Eeprom_AppendCrc16At(uint8_t *record, uint16_t record_len, uint16_t crc_offset, uint16_t crc_span)
{
    uint16_t crc;

    if ((record == NULL) || (crc_offset < crc_span))
    {
        return;
    }
    if ((uint32_t)crc_offset + 2U > record_len)
    {
        return;
    }

    crc = Eeprom_Crc16(record, crc_span);
    Eeprom_WriteU16(&record[crc_offset], crc);
}

/** @brief 写入一条记录并回读比对
 *  @param addr 记录在 EEPROM 中的起始地址
 *  @param record 记录缓冲区
 *  @param len 记录长度
 *  @return true 表示写入且回读一致
 */
bool Eeprom_WriteRecordVerified(uint16_t addr, const uint8_t *record, uint16_t len)
{
    uint8_t readback[EEPROM_RECORD_MAX_SIZE];

    if ((record == NULL) || (len == 0U) || (len > EEPROM_RECORD_MAX_SIZE))
    {
        return false;
    }

    if (BL24C02F_Program(addr, record, len) != SENSOR_OK)
    {
        return false;
    }

    (void)memset(readback, 0, sizeof(readback));
    if (BL24C02F_Read(addr, readback, len) != SENSOR_OK)
    {
        return false;
    }

    return memcmp(record, readback, len) == 0;
}
