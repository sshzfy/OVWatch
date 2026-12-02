#ifndef __SENSOR_STATUS_H__
#define __SENSOR_STATUS_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

    /*
     * 传感器驱动统一返回值：
     *   0      成功
     *   1~15   跨驱动通用错误
     *   16+    各驱动私有的初始化/运行阶段错误
     */
    typedef uint8_t Sensor_Status_t;

    typedef enum
    {
        SENSOR_OK = 0U,                  // 操作成功
        SENSOR_ERR_MUTEX = 1U,           // 设备锁或总线锁不可用
        SENSOR_ERR_I2C = 2U,             // I2C 事务失败
        SENSOR_ERR_ID = 3U,              // 器件 ID 不匹配
        SENSOR_ERR_NOT_READY = 4U,       // 数据或 FIFO 尚无可用内容
        SENSOR_ERR_NOT_INITIALIZED = 5U, // 驱动尚未初始化
        SENSOR_ERR_PARAM = 6U,           // 参数错误
        SENSOR_ERR_CRC = 7U,             // 数据校验失败
        SENSOR_ERR_TIMEOUT = 8U,         // 器件状态等待超时
        SENSOR_ERR_READBACK = 9U,        // 寄存器回读值不符合预期
        SENSOR_ERR_DRIVER_BASE = 16U,    // 驱动私有错误码起始值
    } Sensor_ErrorCode_t;

#ifdef __cplusplus
}
#endif

#endif /* __SENSOR_STATUS_H__ */
