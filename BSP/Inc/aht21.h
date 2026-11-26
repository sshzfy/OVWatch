#ifndef __AHT21_H__
#define __AHT21_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include "soft_i2c.h"

#include <stdint.h>

#include "semphr.h"

#define AHT21_ADDR 0x38 // AHT21 I2C 地址

/* 命令 */
#define AHT21_CMD_INIT               0xBE // 初始化命令
#define AHT21_CMD_MEASURE            0xAC // 测量命令
#define AHT21_CMD_SOFTRESET          0xBA // 软件复位命令
#define AHT21_CMD_READ_STATUS        0x71 // 读取状态寄存器命令

/* 状态寄存器 */
#define AHT21_STATUS_BUSY        (1 << 7) // Bit7：忙标志，1=测量中
#define AHT21_STATUS_CAL         (1 << 3) // Bit3：校准标志，1=已校准

/* 转换因子 */
#define AHT21_FACTOR        1048576.0f

/* 错误码 */
#define AHT_ERR_MUTEX        6U    // 事务锁未创建，无法安全访问 AHT21

    /* 数据结构 */
    typedef struct
    {
        float temperature; // 温度，单位：℃
        float humidity;    // 相对湿度，单位：%RH
    } AHT_Data_t;

    void AHT_CreateMutex(void);
    void AHT_MutexDelete(void);
    uint8_t AHT_Init(void);
    uint8_t AHT_ReadData(AHT_Data_t *data);
    uint8_t AHT_SoftReset(void);



#ifdef __cplusplus
}
#endif

#endif /* __AHT21_H__ */
