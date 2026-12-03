#ifndef __BL24C02F_H__
#define __BL24C02F_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>
#include "sensor_status.h"

#define BL24C02F_ADDR 0x50U // 7 位 I2C 地址

#define BL24C02F_TOTAL_SIZE 256U                                       // 总容量 256 字节
#define BL24C02F_PAGE_SIZE 16U                                         // 每页 16 字节
#define BL24C02F_PAGE_COUNT (BL24C02F_TOTAL_SIZE / BL24C02F_PAGE_SIZE) // 总页数 16 页

#define BL24C02F_WRITE_CYCLE_MS 5U // BL24C02F 单次页写周期最大 3 ms，留出余量后再发起下一次事务

    Sensor_Status_t BL24C02F_Init(void);
    Sensor_Status_t BL24C02F_Program(uint16_t addr, const uint8_t *data, uint16_t len);
    Sensor_Status_t BL24C02F_ProgramPage(uint8_t page, const uint8_t *data);
    Sensor_Status_t BL24C02F_Read(uint16_t addr, uint8_t *data, uint16_t len);
    Sensor_Status_t BL24C02F_ReadPage(uint8_t page, uint8_t *data);

#ifdef __cplusplus
}
#endif

#endif /* __BL24C02F_H__ */
