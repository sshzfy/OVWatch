#ifndef __BSP_LOCK_H__
#define __BSP_LOCK_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>

#include "FreeRTOS.h"
#include "semphr.h"

#define BSP_LOCK_TIMEOUT_MS 500U // 设备/总线锁的等待上限。最长合法持锁是 AHT21 测量的 80~200 ms

    typedef struct
    {
        SemaphoreHandle_t handle; // 互斥量句柄，NULL 表示尚未创建
    } BspLock_t;

    bool BspLock_Ensure(BspLock_t *lock);
    bool BspLock_IsReady(const BspLock_t *lock);
    bool BspLock_Take(BspLock_t *lock);
    void BspLock_Give(BspLock_t *lock);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_LOCK_H__ */
