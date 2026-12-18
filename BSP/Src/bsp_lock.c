#include "bsp_lock.h"

#include "task.h"

/* ================ 锁创建与状态 ================ */

/** @brief 按需创建互斥量，返回是否已就绪 */
bool BspLock_Ensure(BspLock_t *lock)
{
    if (lock == NULL)
    {
        return false;
    }

    if ((lock->handle == NULL) && (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        lock->handle = xSemaphoreCreateMutex();
    }

    return lock->handle != NULL;
}

/** @brief 锁句柄是否可用 */
bool BspLock_IsReady(const BspLock_t *lock)
{
    return (lock != NULL) && (lock->handle != NULL);
}

/* ================ 获取与释放 ================ */

/** @brief 等待获取锁，超时上限 BSP_LOCK_TIMEOUT_MS；未就绪时直接返回 false */
bool BspLock_Take(BspLock_t *lock)
{
    if (!BspLock_IsReady(lock))
    {
        return false;
    }

    return xSemaphoreTake(lock->handle, pdMS_TO_TICKS(BSP_LOCK_TIMEOUT_MS)) == pdTRUE;
}

/** @brief 释放锁；句柄为空时静默忽略 */
void BspLock_Give(BspLock_t *lock)
{
    if (BspLock_IsReady(lock))
    {
        (void)xSemaphoreGive(lock->handle);
    }
}
