# UI 调试标记使用指南

> 适用工程：OV-Watch（STM32F411 + FreeRTOS + LVGL 8.3）
>
> 相关文件：`BSP/Inc/ui_debug.h`、`BSP/Src/ui_debug.c`

## 1. 功能说明

`ui_debug` 用于在没有串口调试条件时，通过 LCD 的 Home 页面显示错误码：

- Home 页面左上角显示一个 8×8 红色圆点；
- 红点右侧显示 `E<code>`，例如 `E35`；
- 上报函数可以在任意普通任务中调用；
- 只有显示任务可以执行 LVGL 绘制，避免跨任务访问 LVGL；
- 当前只显示最后一次待处理错误码，不保存历史记录。

## 2. 文件与工程配置

| 文件 | 作用 |
|---|---|
| `BSP/Inc/ui_debug.h` | 对外接口声明 |
| `BSP/Src/ui_debug.c` | 上报状态缓存、Home 页面诊断控件和 LVGL 绘制 |
| `Task/Src/task_display.c` | 显示任务中周期调用 `UiDebug_Process()` |

Keil 工程已经将 `ui_debug.c` 放入 `Application/User/BSP` 分组，并将 `BSP/Inc` 加入头文件搜索路径。业务代码直接包含：

```c
#include "ui_debug.h"
```

`BSP/Inc` 和 `BSP/Src` 是项目约定的 BSP 目录结构；新增工程或迁移工程时需要同时保证：

1. 编译 `BSP/Src/ui_debug.c`；
2. 头文件搜索路径包含 `BSP/Inc`；
3. 显示任务调用了 `UiDebug_Process()`。

## 3. 对外接口

| 接口 | 调用上下文 | 说明 |
|---|---|---|
| `UiDebug_ReportError(uint32_t code)` | 任意普通任务 | 上报非 0 错误码；最多保留最新一次上报 |
| `UiDebug_ClearError(void)` | 任意普通任务 | 请求清除 Home 页面诊断标记 |
| `UiDebug_Process(void)` | 仅显示任务 | 消费上报状态并更新 LVGL；必须周期调用 |

### 3.1 上报错误码

```c
#include "ui_debug.h"

if (SensorI2C_Init() == false)
{
    UiDebug_ReportError(1U);
}
```

`code` 为 `0` 时等价于调用 `UiDebug_ClearError()`：

```c
UiDebug_ReportError(0U);
```

### 3.2 清除错误标记

```c
UiDebug_ClearError();
```

清除操作不是同步完成的。下一次显示任务执行 `UiDebug_Process()` 后，红点和文字才会隐藏。

### 3.3 在显示任务中消费并绘制

`UiDebug_Process()` 只能在显示任务中调用，并且应在 LVGL 初始化、Home 页面创建之后执行。当前 `TaskDisplay` 的调用位置如下：

```c
/* 其他 LVGL 数据处理 */

UiDebug_Process();

lvgl_delay_ms = TaskDisplay_GetLvglDelay();
vTaskDelay(pdMS_TO_TICKS(lvgl_delay_ms));
```

如果上报发生在 `ui_Home` 创建之前，待显示状态会被保留，等 Home 创建后的下一轮 `UiDebug_Process()` 再显示。

## 4. 使用约束

1. `UiDebug_ReportError()` 和 `UiDebug_ClearError()` 可以在其他任务中调用，但不要在中断服务函数中调用。
2. 不要在其他任务中直接调用 `lv_*`，也不要在其他任务中调用 `UiDebug_Process()`。
3. 该接口只负责“在 Home 上显示一个错误码”，不负责日志、历史记录或错误恢复。
4. 多次连续上报时，后面的错误码会覆盖前面的错误码；显示任务一次处理只显示最新值。
5. 诊断标记只显示在 Home 页面。离开 Home 后不会在其他页面绘制，返回 Home 时标记仍然存在。
6. 如果多个模块同时使用错误码，应统一分配号段，避免同一个号码表示不同故障。

## 5. 当前诊断码表

当前传感器链路使用以下临时诊断码：

| 代码 | 含义 |
|---|---|
| 0 | 清除标记 |
| 1 | 传感器公共 I2C 初始化失败 |
| 2 | 环境传感器队列创建失败 |
| 3 | 环境传感器任务创建失败 |
| 6 | MPU6050 初始化失败 |
| 10 | AHT21 初始化成功（临时轨迹） |
| 11 | 环境传感器任务创建成功（临时轨迹） |
| 20 | 环境传感器任务启动（临时轨迹） |
| 21 | 开始一次 AHT21 读取（临时轨迹） |
| 22 | AHT21 读取成功（临时轨迹） |
| 23 | 环境数据已写入队列（临时轨迹） |
| 31 / 32 / 36 / 37 / 38 | AHT21 读取返回通用错误：设备锁 / I2C / 参数 / CRC / 超时（`30 + 返回值`） |
| 40 | 显示任务收到环境数据（临时轨迹） |
| 41 | 环境 UI 更新完成（临时轨迹） |
| 51 / 52 | AHT21 初始化返回通用错误：设备锁 / I2C（`50 + 返回值`） |

成功阶段的编号用于定位数据链卡在哪一步。问题确认解决后，建议删除成功轨迹，只保留真正的错误上报。

## 6. 新增诊断码的建议流程

1. 在本文档的码表中登记新错误码，避免重复。
2. 在真正可能失败的调用之后立即上报，不要只在上层统一上报。
3. 如果模块能够自动恢复，在恢复成功后调用 `UiDebug_ClearError()`。
4. 调用处使用无符号常量，例如 `UiDebug_ReportError(72U);`。
5. 重新编译并烧录，观察 Home 左上角最终稳定显示的代码。

## 7. 常见问题

### 7.1 LCD 上没有红点或错误码

依次检查：

1. `TaskDisplay` 是否正在运行；
2. `ui_init()` 是否已经创建 Home；
3. `TaskDisplay` 主循环是否调用了 `UiDebug_Process()`；
4. 是否有后续的 `UiDebug_ClearError()` 清除了标记；
5. Home 页面是否处于当前显示页面。

### 7.2 错误码一直停留在旧的数值

当前只显示“最新待处理状态”，不会记录完整历史。请确认：

- 出错任务是否真的执行到了新的 `UiDebug_ReportError()`；
- 成功后是否调用了清除接口；
- 是否有更高优先级的任务长期阻塞显示任务。

### 7.3 能不能直接在业务任务里显示文字

不能。业务任务只应调用 `UiDebug_ReportError()`。LVGL 只能在显示任务中访问，否则可能造成显示异常、死机或难以定位的竞态问题。

## 8. 编译检查

修改 `ui_debug.c/.h` 或 Keil 文件分组后，至少执行一次 Keil 编译，并确认：

```text
0 Error(s), 0 Warning(s)
```

如果工程仍有上游警告，应确认本次修改的 BSP、Task 文件没有新增警告。