#include "eeprom_record.h"

#include "bl24c02f.h"

#include <string.h>

/* ================ CRC 与记录编解码 ================ */

/** @brief 计算 CRC16（CCITT-FALSE：poly=0x1021, init=0xFFFF, 不反射）
 *  @param data 数据指针
 *  @param length 字节数
 *  @return 16 位校验值
 */
static uint16_t Eeprom_Crc16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = 0xFFFFU;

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
 *  @param magic 魔数字节串
 *  @param magic_len 魔数长度
 *  @param version 期望的版本号
 *  @return true 表示头部匹配
 */
bool Eeprom_RecordHeaderMatches(const uint8_t *record, const uint8_t *magic, uint8_t magic_len, uint8_t version)
{
    if (memcmp(record, magic, magic_len) != 0)
    {
        return false;
    }

    return record[magic_len] == version;
}

/** @brief 校验记录中的 CRC16：CRC 存放在 crc_offset，覆盖它之前的全部字节
 *  @param record 记录缓冲区
 *  @param crc_offset CRC 字段在记录中的偏移，同时是 CRC 覆盖的字节数
 *  @return true 表示 CRC 一致
 */
bool Eeprom_RecordCrcMatches(const uint8_t *record, uint16_t crc_offset)
{
    uint16_t crc_expected = Eeprom_ReadU16(&record[crc_offset]);
    uint16_t crc_actual = Eeprom_Crc16(record, crc_offset);

    return crc_expected == crc_actual;
}

/** @brief 向记录缓冲区写入 16 位小端值 */
void Eeprom_WriteU16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value & 0xFFU);
    data[1] = (uint8_t)(value >> 8);
}

/** @brief 从记录缓冲区读取 16 位小端值 */
uint16_t Eeprom_ReadU16(const uint8_t *data)
{
    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
}

/** @brief 在记录中写入 CRC16：存放在 crc_offset，覆盖它之前的全部字节
 *  @param record 记录缓冲区
 *  @param crc_offset CRC 字段在记录中的偏移
 */
void Eeprom_AppendCrc16(uint8_t *record, uint16_t crc_offset)
{
    uint16_t crc = Eeprom_Crc16(record, crc_offset);

    Eeprom_WriteU16(&record[crc_offset], crc);
}

/* ================ EEPROM 记录读写 ================ */

/** @brief 读取一条原始记录；所有持久化模块共用的唯一读取入口
 *  @param addr 记录在 EEPROM 中的起始地址
 *  @param record 输出缓冲，长度必须为 len
 *  @param len 记录长度
 *  @return true 表示读取成功
 */
bool Eeprom_ReadRecord(uint16_t addr, uint8_t *record, uint16_t len)
{
    return BL24C02F_Read(addr, record, len) == SENSOR_OK;
}

/** @brief 写入一条记录并回读比对，确认 EEPROM 内容与预期一致
 *  @param addr 记录在 EEPROM 中的起始地址
 *  @param record 记录缓冲区，长度必须为 len
 *  @param len 记录长度
 *  @return true 表示写入且回读一致
 *  @note 所有持久化模块共用的唯一写入入口，避免各自重复实现写+回读。
 *        本函数不判断记录内容是否合法，调用方先自行校验。
 */
bool Eeprom_WriteRecordVerified(uint16_t addr, const uint8_t *record, uint16_t len)
{
    uint8_t readback[EEPROM_RECORD_MAX_SIZE];

    if (BL24C02F_Program(addr, record, len) != SENSOR_OK)
    {
        return false;
    }

    if (BL24C02F_Read(addr, readback, len) != SENSOR_OK)
    {
        return false;
    }

    return memcmp(record, readback, len) == 0;
}
