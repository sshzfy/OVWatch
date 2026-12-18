# 系统状态显示使用指南

> 适用工程：OV-Watch（STM32F411 + FreeRTOS + LVGL 8.3）
>
> 相关文件：`User/Inc/App/app_info.h`、`User/Src/App/app_info.c`、
> `User/Src/UI/ui_info_view.c`

## 1. 功能说明

`app_info` 中的状态部分保存最近一次错误码，Info（详细信息）页把它显示为“系统状态”行：

- 无错误：绿色 `系统状态:正常`；
- 有错误：红色 `系统状态:故障 E<code>`，例如 `故障 E35`；
- 上报函数可以在任意普通任务中调用；
- 只有显示任务可以执行 LVGL 绘制，避免跨任务访问 LVGL；
- 只保留最后一次错误码，不保存历史记录；
- Info 页底部在开启调试开关时显示 5 个任务的栈占用百分比，第一行是总占用。

Info 页的 `ui_StatusLabel` / `ui_SystemLabel` 是 `UI/screens/ui_Info.c` 里的占位标签，
由 `ui_info_view.c` 在运行时填充；重新导出 SquareLine 时必须保留这两个控件和可垂直滚动的 `ui_Panel3`。

## 2. 文件与工程配置

| 文件 | 作用 |
|---|---|
| `User/Inc/App/app_info.h` | 错误码枚举、任务栈占用百分比结构体与对外接口 |
| `User/Src/App/app_info.c` | 单字状态存储（无锁）；`uxTaskGetSystemState()` 读取、百分比换算与 1 秒缓存 |
| `User/Inc/UI/ui_info_view.h` | `UiInfoView_Load()` / `UiInfoView_Update()` 声明 |
| `User/Src/UI/ui_info_view.c` | Info 页状态行与栈占用百分比填充 |
| `UI/screens/ui_Info.c` | 生成文件中的状态/栈占用占位标签 |
| `Task/Src/task_display.c` | 显示任务中周期调用 `UiInfoView_Update()` |

Keil 工程配置：

- `app_info.c` 位于 `Application/User/App` 分组；
- `ui_info_view.c` 位于 `Application/User/App` 分组（与其它视图文件一起）；
- 头文件搜索路径包含 `User/Inc/App` 和 `User/Inc/UI`；
- `FreeRTOSConfig.h` 中 `configUSE_TRACE_FACILITY = 1`（栈占用百分比显示的前提）。

业务代码直接包含：

```c
#include "app_info.h"
```

### 2.1 调试开关：任务栈占用可视化

任务栈占用统计与 Info 页显示是可选调试功能，开关在 `User/Inc/App/app_info.h`：

```c
#define APP_DEBUG_TASK_STACK_USAGE 0U  /* 0=关闭；调试时改为 1U 启用 */
```

- `1U`（调试开启）：编译 `AppTaskStats_GetStackUsage()` 与 `ui_info_view.c` 的栈占用文本，Info 页显示 `total usage / Display / Input / Sensor / Motion / Datasave`，需要 `configUSE_TRACE_FACILITY = 1`。
- `0U`（当前工程配置）：`AppTaskStats_*` 的类型、实现和静态缓存全部不编译，`ui_info_view.c` 隐藏生成的 `ui_SystemLabel` 占位标签，Info 页只显示“系统状态”；不再调用 `uxTaskGetSystemState()`。

修改开关后需要完整重新编译；当前工程 `FreeRTOSConfig.h` 的 `configUSE_TRACE_FACILITY` 保持为 1，即使关闭调试开关也不影响功能（仅不再使用该统计）。

## 3. 对外接口

| 接口 | 调用上下文 | 说明 |
|---|---|---|
| `AppStatus_Report(uint32_t code)` | 任意普通任务 | 写入错误码；`0` 表示恢复正常 |
| `AppStatus_Get(void)` | 显示任务 | 读取当前错误码 |
| `AppTaskStats_GetStackUsage(AppTaskStats_t *out)` | 显示任务 | 开启 `APP_DEBUG_TASK_STACK_USAGE` 时可用；读取 6 个栈占用百分比（总 + 5 任务） |
| `UiInfoView_Update(void)` | 仅显示任务 | 填充 Info 页状态行和栈占用百分比 |

### 3.1 上报错误码

```c
#include "app_info.h"

if (SensorI2C_Init() == false)
{
    AppStatus_Report(APP_STATUS_SENSOR_I2C_INIT);
}
```

带返回值的情况使用区间基址加 `Sensor_Status_t`：

```c
AppStatus_Report((uint32_t)APP_STATUS_AHT_READ_BASE + (uint32_t)read_result);
```

`code` 为 `0` 表示恢复正常：

```c
AppStatus_Report(0U);
```

`AppStatus_Report()` 只做一次赋值，不操作 LVGL，可以在任意普通任务中调用。
多次连续上报时，后面的错误码会覆盖前面的错误码，只保留最新值。

### 3.2 在显示任务中刷新

`UiInfoView_Update()` 只能在显示任务中调用，当前位于 `TaskDisplay` 主循环：

```c
/* 其他 LVGL 数据处理 */

UiInfoView_Update();

lvgl_delay_ms = TaskDisplay_GetLvglDelay();
vTaskDelay(pdMS_TO_TICKS(lvgl_delay_ms));
```

首次进入 Info 页后才会填充占位标签。在此之前上报的错误码会保留，
进入页面后的下一轮刷新会显示出来。页面回收后 `ui_Info` 变成新对象时，
`ui_info_view.c` 通过指针比较重置缓存并重新填充。

### 3.3 栈占用百分比

开启 `APP_DEBUG_TASK_STACK_USAGE`（调试时设为 `1U`）时，`UiInfoView_Update()` 还会调用 `AppTaskStats_GetStackUsage()`，把 6 个百分比写入 `ui_SystemLabel`：

```text
总占用:21%
Display:17%
Input:16%
Sensor:30%
Motion:26%
Datasave:53%
```

每个任务 = (配置栈大小 - `usStackHighWaterMark`) / 配置栈大小 × 100%；
总占用 = 实际统计到的任务已用栈之和 / 这些任务栈大小之和 × 100%，不是各任务百分比的简单相加；任务缺失时只统计实际存在的任务。
任务未创建或统计不到时显示 `--`。
`AppTaskStats_GetStackUsage()` 内部最多每秒调用一次 `uxTaskGetSystemState()`，其余时间返回缓存。
前提是 `FreeRTOSConfig.h` 中 `configUSE_TRACE_FACILITY = 1`。关闭调试开关后不调用该接口，`ui_SystemLabel` 会被隐藏。

## 4. 使用约束

1. `AppStatus_Report()` 可以在其它任务中调用，但不要在中断服务函数中调用。
2. 不要在其他任务中直接调用 `lv_*`，也不要调用 `UiInfoView_Update()`。
3. 只保留最后一次错误码；后上报的覆盖先上报的。
4. 状态只显示在 Info 页，首页不再显示诊断标记。
5. 故障码会一直保留，直到下一次故障覆盖或调用 `AppStatus_Report(0U)` 清除。
6. 新增传感器或阶段时，应统一在 `AppStatus_Code_t` 中分配号段，避免同一个号码表示不同故障。
7. 栈占用百分比每秒刷新一次；只在显示任务调用 `UiInfoView_Update()` 时读取。
8. `configUSE_TRACE_FACILITY = 1` 是栈占用百分比显示的前提。

## 5. 当前错误码表

码值定义在 `User/Inc/App/app_info.h` 的 `AppStatus_Code_t`，调用点使用枚举名，不再写裸数字。`rc` 表示 `Sensor_Status_t`：1=设备锁、2=I2C、3=ID、4=未就绪、5=未初始化、6=参数、7=CRC、8=超时；MPU 初始化还可能返回 `MPU_ErrorCode_t` 的 16~25。

| 代码 | 枚举名 | 含义 |
|---|---|---|
| 0 | — | 恢复正常（`AppStatus_Report(0)`） |
| 1 | `APP_STATUS_SENSOR_I2C_INIT` | 传感器公共 I2C 初始化失败 |
| 2 | `APP_STATUS_AHT_QUEUE` | AHT21 队列创建失败 |
| 3 | `APP_STATUS_SENSOR_TASK` | 传感器任务创建失败（AHT21/气压共用） |
| 4 | `APP_STATUS_BARO_QUEUE` | 气压计队列创建失败 |
| 7 | `APP_STATUS_MOTION_QUEUE` | 运动任务队列创建失败 |
| 8 | `APP_STATUS_MOTION_TASK` | 运动任务创建失败 |
| 30+`rc` | `APP_STATUS_AHT_READ_BASE` | AHT21 读取返回通用错误 |
| 50+`rc` | `APP_STATUS_AHT_INIT_BASE` | AHT21 初始化返回通用错误 |
| 70+`rc` | `APP_STATUS_BARO_READ_BASE` | 气压读取返回通用错误 |
| 80+`rc` | `APP_STATUS_BARO_INIT_BASE` | 气压初始化返回通用错误 |
| 100+`rc` | `APP_STATUS_MPU_INIT_BASE` | MPU6050 初始化返回具体阶段（通用错误或 `MPU_ERR_*`） |

例：AHT21 读取 CRC 校验失败上报 `37`（30+7）；AHT21 初始化 I2C 失败上报 `52`（50+2）；MPU 加载 DMP 固件失败上报 `120`（100+20）；MPU 自检采样 I2C 错误上报 `102`（100+2）。

**码段分配约定**

| 区间 | 用途 |
|---|---|
| 1–8 | 启动阶段固定故障 |
| 30–39 | AHT21 读取 |
| 50–59 | AHT21 初始化 |
| 70–79 | 气压读取 |
| 80–89 | 气压初始化 |
| 100–129 | MPU6050 初始化 |

新增传感器或阶段时，在 `AppStatus_Code_t` 里分配新的 10 值区间，不要复用已占用的号段。成功路径不再上报状态码（2026-12-08 清理）。

MPU 自检的某个轴不通过时（常见于启动时设备被移动或克隆芯片），`MPU_DMP_Init()` 仍返回成功，不显示故障码；本次不写零偏，由 `DMP_FEATURE_GYRO_CAL` 在静止后自动校准。原始自检位图保存在 `g_mpu_self_test_result`：bit0=陀螺失败、bit1=加速度计失败、0=自检采样阶段 I2C 错误、0xFF=未运行到自检；只有 I2C 错误会让初始化返回 `SENSOR_ERR_I2C`。

## 6. 新增错误码的建议流程

1. 在 `AppStatus_Code_t` 里分配码值：固定故障用具体名字，带返回值的用 `*_BASE + rc`。
2. 在真正可能失败的调用之后立即上报，不要只在上层统一上报。
3. 如果模块能够自动恢复，在恢复成功后调用 `AppStatus_Report(0U)`。
4. 调用处使用枚举名，例如 `AppStatus_Report(APP_STATUS_BARO_READ_BASE + (uint32_t)result);`。
5. 重新编译并烧录，进入“设置 -> 详细信息”，观察“系统状态”行最终稳定显示的内容。

## 7. 常见问题

### 7.1 Info 页没有状态行

依次检查：

1. `TaskDisplay` 是否正在运行；
2. Info 页是否已经创建（`ui_Info != NULL`）；
3. `TaskDisplay` 主循环是否调用了 `UiInfoView_Update()`；
4. 是否进入了“设置 -> 详细信息”页面。

### 7.2 状态一直停留在旧数值

当前只显示“最后一次上报”，不会记录完整历史。请确认：

- 出错任务是否真的执行到了新的 `AppStatus_Report()`；
- 恢复后是否调用了 `AppStatus_Report(0U)`；
- 是否有更高优先级的任务长期阻塞显示任务。

### 7.3 能不能直接在业务任务里显示文字

不能。业务任务只应调用 `AppStatus_Report()`。LVGL 只能在显示任务中访问，否则可能造成显示异常、死机或难以定位的竞态问题。

### 7.4 为什么不用临界区

状态只有一个对齐的 32 位变量。Cortex-M4 上单次 32 位读写是原子的，读取方最多拿到“旧值”或“新值”，不会读到半个错误码；对“显示最后一个错误码”的语义没有影响。

## 8. 编译检查

修改 `app_info.c/.h`、`ui_info_view.c` 或 Keil 文件分组后，至少执行一次 Keil 编译，并确认：

```text
0 Error(s)
```

如果工程仍有上游警告，应确认本次修改的 UI、Task 文件没有新增警告。
