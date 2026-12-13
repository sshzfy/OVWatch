# OV-Watch 后续开发与死代码清理实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 在保持当前可用功能不回归的前提下，清理"已实现但永远不会用到"的函数封装，并交付一轮手表核心体验（屏幕超时/抬腕唤醒/配置持久化）与秒表功能。

**Architecture:** 保持现有分层不变（BSP 驱动 → Task 周期任务 → 单槽队列 → TaskDisplay 独占 LVGL）。清理阶段只删除符号与声明，不改调用关系；新功能沿用"其他任务只发事件、显示任务独占 LVGL"的约束。抬腕事件由 TaskMotion 通过队列发给 TaskDisplay，显示任务再操作背光。

**Tech Stack:** STM32F411CEU6、STM32 HAL、FreeRTOS（heap_4，24 KB）、LVGL 8.3.11、Keil MDK ARMCC 5.06、BL24C02F EEPROM。

**Spec:** `Docs/OV-Watch_Development_Notes.md`（现状与约束）+ 本文件第 3 节的死代码审计结论。

---

## Global Constraints

- 编译器：ARMCC 5.06（C99，`--c99`），不得使用 C11 特性。
- 构建命令（每次任务结束必须执行，输出必须是 `0 Error(s)`）：
  `cmd /c "D:\Keil5\UV4\UV4.exe -b MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_task.log"`
- 基线警告：**24 条**（已实测）。构成：LVGL 上游 20 条、`heartrate.h/.c` 3 条（两处文件末尾无换行 + 一处枚举混用）、`ui_navigation.c` 未使用静态函数 1 条。清理后的期望值：Task 1 结束 23 条，Task 2 结束 **20 条**，Task 3 及之后保持 20 条。若任务 4–9 新增警告，必须在本任务内消除。
- **当前实测基线（2026-12-04，提交 `bb8cf15` 之后）：`0 Error(s)`，24 警告，`Code=163548 RO-data=231452 RW-data=1232 ZI-data=97448`。**
- 未提交的工作区改动（非本次任务产生，请勿卷入提交）：`Docs/LVGL_TrueColorAlpha_to_Indexed8_Guide.md`、`UserLib/Lvgl/porting/lv_port_disp.c`（20 行双缓冲）、`init` 删除。提交时务必用路径限定。
- **绝对禁止修改** `UserLib/`、`Drivers/`、`Core/Src/*_hal_msp.c`、`Core/Src/stm32f4xx_it.c` 的 FreeRTOS 向量转发段。
- 所有 `lv_*` 调用只能出现在 `TaskDisplay` 上下文（含其调用的 `Ui*` 函数）。
- 其他任务与显示任务之间只能通过 FreeRTOS 队列/任务通知通信。
- 传感器访问必须遵守"设备锁 → 总线锁"顺序。
- 新增文件必须同时加入 `MDK-ARM/Project3_OVWatch.uvprojx` 的正确分组（手改 XML，参考同组 `FilePath` 格式 `..\BSP\Src\xxx.c`）。
- 中文字符串使用 `ui_font_Cn16`/`ui_font_Cn32`；新增汉字必须先确认字库已包含，否则改用图元或英文。
- 文档同步：`Docs/OV-Watch_Development_Notes.md` 在最后一步统一更新。

---

## Review Focus

以下 5 类是本次改动最可能伤到实际使用者的地方，每个都在对应任务里配了测试或验证步骤。

1. **唤醒误触发**：放在桌上、走路、坐车时的加速度噪声会不会被当成"抬腕"而频繁点亮屏幕。期望：静止和连续振动时不亮屏。
2. **熄屏后无法唤醒**：屏幕超时关背光后，触摸是否还能工作、抬腕是否能恢复。期望：任一唤醒源都能在 500 ms 内恢复亮度且不丢触摸。
3. **配置写入磨损与掉电一致性**：每次改亮度都写 EEPROM 会快速消耗擦写寿命；掉电时可能只写了一半。期望：只在离开设置页或值稳定后写一次，且写入后回读校验。
4. **EEPROM 地址冲突**：触摸校准已占用 `0x00..0x0F`。新增配置记录若重叠会静默破坏校准数据。期望：新记录从 `0x10` 起，两者读写互不影响。
5. **删除函数时误删在用的内部依赖**：`HRSx_Set`、`HeartRate_LedApply` 等虽然对外 API 全未使用，但若部分保留会造成半删状态无法编译。期望：整文件或整组删除，编译零错误。
6. **任务拆分后的接线遗漏**：`TaskMotion` 从 `task_sensor.c` 拆出后，若 `task_init.c` 未调用 `TaskMotion_Create()`，MPU 数据将静默停止更新且无任何报错。期望：map 文件中能看到 `task_init.o(i.TaskInit) refers to task_motion.o(i.TaskMotion_Create)`。

---

## 执行记录

| 日期 | 提交 | 内容 | 构建结果 |
|---|---|---|---|
| 2026-12-04 | `bb8cf15` | 清理 `lcd`/`soft_i2c`/`touch`/`bl24c02f` 共 6 个死函数；拆分 `TaskMotion`（仅数据搬运） | `0 Error(s)` / 24 警告；`Code` 163528→163548；链接器丢弃项目代码 2656→2368 B |
| 2026-12-05 | 未提交（用户要求） | 设置页四控件接真实业务；屏幕超时与触摸唤醒；`ui_time_math.h` 合并进 `ui_view` | `0 Error(s)` / 24 警告；`Code` 163548→164348；`RO-data` +20 B；`RW-data` 1232→1244 |
| 2026-12-07 | 未提交（用户要求） | 抽出 `eeprom_record` 公共模块；触摸校准迁移到 `User/App/touch_cal.c` 并修复「进入即擦除」；设置持久化写入 EEPROM `0x10` 单页 | `0 Error(s)` / 24 警告；`Code` 165340→166704 |
| 2026-12-08 | 未提交（用户要求） | 本轮 5 项：①删除调试成功码上报；⑤修 AHT 锁缺陷；⑦合并手势规则 + 环境页刷新去重；⑧抽出 `bsp_lock` 统一 7 处锁样板；⑨`AppSettings` setter 化 | `0 Error(s)` / 24 警告；`Code` 166664→166916；主机测试 234 项全过 |

**本轮裁决（Ruling，2026-12-05）：**

1. **设置值不写 EEPROM，只存 RAM** — 用户明确决定「暂时不做保存，存储部分后面重新规划」。代价：重启后亮度/亮屏时间/开关全部回默认值。
2. **`Task 7` 的产物统一放在 `ui_view.c/.h`，不新建 `ui_settings_view` / `app_settings`** — 用户要求「相关函数在 ui_view 中统一实现」。代价：`ui_view.c` 职责变宽（传感器 + 时钟 + 设置 + 熄屏），后续若继续膨胀需拆分。
3. **`ui_view.h` 不引入 LVGL 头文件** — 对外只暴露按值传参的 setter，`lv_*` 控件读取留在 `ui_Config.c` 的薄包装里。代价：`ui_Config.c` 需要多四个 10 行的包装函数。
4. **屏幕超时状态机并入 `ui_view.c`（`UiConfigView_Tick`）而非新建 `app_power`** — 与「统一在 ui_view」一致，且本轮只有背光控制，没有独立的电源管理逻辑。代价：将来做 LCD 电源/触摸休眠时需再拆。
5. **亮屏时间下拉框按索引存 `0..4`，映射 {5,10,15,30,60} 秒** — 直接存秒数会让 UI 与业务耦合，存索引便于后续增删档位。代价：改档位表需同步迁移旧值（当前不持久化，暂无影响）。
6. **`ui_time_math.h` 删除，`UiClockTime_IsValid24` 变为 `ui_view.c` 中的普通函数** — 原来 `static inline` 只服务一个调用点，独立头文件没有价值。代价：`Code` +60 字节（不再内联展开）。

---

**本轮裁决（Ruling）：**

1. **`wdog` 的两个函数暂不删除** — 看门狗整体方案（何时启用、喂狗策略、是否配合任务健康检查）尚未确定，此时删除 `Wdog_Enable`/`Wdog_Feed` 会在启用时被迫重写。代价：多保留 28 字节死代码。
2. **`TaskMotion_Create(bool mpu_ready)` 采用参数而非读取就绪标志位** — `TASK_SENSOR_MPU_READY` 已从 `task_sensor.h` 移除，MPU 归 TaskMotion 自身管理。代价：`task_init.c` 需多一个局部变量。
3. **`TaskMotion_Create()` 在 MPU 未就绪时返回 `true`** — 视为"无需创建"而非失败，避免 `task_init.c` 因可选传感器缺失而进入 `Error_Handler()`。代价：MPU 故障时无显式错误路径，仅诊断码 6。
4. **`TaskMotion_ConsumeRaw` 当前无调用者** — 这是刻意的：本轮只做拆分不实现运动逻辑，接口先就位。代价：它会出现在链接器的"已丢弃符号"列表中，属预期而非回归。
5. **`config.h` 中 `TASK_MOTION_*` 常量保留** — 仍被 `task_motion.c` 使用（任务名、栈、优先级、周期）。代价：无。

---

## 1. 文件结构规划

### 1.1 新增文件

| 文件 | 职责 | 状态 |
|---|---|---|
| `Task/Inc/task_motion.h` | 运动任务对外接口：创建、消费最新原始数据 | **已创建** |
| `Task/Src/task_motion.c` | MPU6050 周期读取 + 单槽队列发布（无运动判定） | **已创建** |
| `User/Inc/App/app_settings.h` | 运行期配置结构体与默认值、加载/保存接口 | 待创建 |
| `User/Src/App/app_settings.c` | BL24C02F 配置区读写、校验、缓存 | 待创建 |
| `User/Inc/App/stopwatch.h` | 秒表状态机接口 | 待创建 |
| `User/Src/App/stopwatch.c` | 计时、计次、暂停/复位，基于 `xTaskGetTickCount()` | 待创建 |
| `User/Inc/UI/ui_settings_view.h` | 设置页控件与业务状态同步接口 | 待创建 |
| `User/Src/UI/ui_settings_view.c` | 亮度滑块、亮屏时间下拉、抬腕开关的读写与显示刷新 | 待创建 |
| `User/Inc/UI/ui_stopwatch_view.h` | 秒表页刷新接口 | 待创建 |
| `User/Src/UI/ui_stopwatch_view.c` | 秒表页标签刷新与按钮事件实现 | 待创建 |

### 1.2 修改文件

| 文件 | 改动 | 状态 |
|---|---|---|
| `Task/Inc/config.h` | 新增熄屏/抬腕/秒表相关常量 | 待改（`TASK_MOTION_*` 已存在并被使用） |
| `Task/Src/task_sensor.c` | 移除 MPU 部分，只保留 AHT21、SPL06 | ✅ 已完成 |
| `Task/Inc/task_sensor.h` | 移除 `TaskSensor_ConsumeMotion` 与 `TASK_SENSOR_MPU_READY` | ✅ 已完成 |
| `Task/Src/task_init.c` | 创建 TaskMotion；初始化心率改为可选；加载配置 | ✅ TaskMotion 部分已完成 |
| `Task/Src/task_display.c` | 消费抬腕事件、驱动屏幕超时、刷新秒表 | 熄屏/触摸唤醒已接入；抬腕与秒表待做 |
| `User/Src/UI/ui_view.c` | 设置状态、控件回显、熄屏状态机；删除空壳 `UiSensorView_UpdateHeartrate` | ✅ 设置与熄屏已完成；空壳待删 |
| `User/Inc/UI/ui_view.h` | 设置与熄屏接口；删除空壳声明 | ✅ 已改；空壳声明待删 |
| `UI/screens/ui_Config.c` | 四控件接真实回调，删除错误绑定 | ✅ 已完成 |
| `UI/ui_events.c` | 秒表按钮改为调用 `Stopwatch_*` | 待改（已改 include 为 `ui_view.h`） |
| `BSP/Inc/*.h`、`BSP/Src/*.c` | 删除死代码（见第 3 节） | ✅ lcd/soft_i2c/touch/bl24c02f 已完成 |
| `Docs/OV-Watch_Development_Notes.md` | 同步构建数字、缓冲行数、接口名、新功能 | ✅ 2026-12-05 已同步

### 1.3 删除文件

| 文件 | 理由 |
|---|---|
| `BSP/Src/heartrate.c` | 全部公开 API 无调用者，且近期不接心率 |
| `BSP/Inc/heartrate.h` | 同上 |
| `User/Src/App/heartrate_algorithm.c` | 空文件，仅含头文件保护 |
| `User/Inc/App/heartrate_algorithm.h` | 空文件 |
| `User/Src/App/timer.c` | 空文件，由 `stopwatch.c` 取代 |
| `User/Inc/App/timer.h` | 空文件，由 `stopwatch.h` 取代 |
| `User/Inc/UI/ui_time_math.h` | ✅ 已于 2026-12-05 删除，`UiClockTime_IsValid24` 并入 `ui_view.c/.h` |

---

## 2. 任务总览

| # | 任务 | 依赖 | 状态 | 产出 |
|---|---|---|---|---|
| 1 | 清理 LVGL 移植层与 UI 生成的死代码 | 无 | 未开始 | 工程可编译，符号减少 |
| 2 | 删除心率驱动整模块 | 1 | 未开始 | 释放约 1.3 KB Flash |
| 3 | 清理 BSP 零散死函数 | 2 | **部分完成** `bb8cf15` | lcd/soft_i2c/touch/bl24c02f 已清理；wdog 待定 |
| 4 | 修复 MPU FIFO 读取策略 | 1 | 未开始 | 姿态数据不再周期性跳变 |
| 5a | 拆分 TaskMotion（仅数据搬运） | 3 | **已完成** `bb8cf15` | 独立任务 + 单槽队列，无运动逻辑 |
| 5b | 实现抬腕/静止判定 | 4, 5a | 未开始 | 抬腕事件可消费 |
| 6 | 配置持久化（EEPROM 单页槽） | 1 | **已完成** 2026-12-07 | 占用 `0x10` 一页，离开设置页时落盘 |
| 7 | 设置页业务接线 | 6 | **已完成** 2026-12-05（RAM） | 开关/滑块/下拉真实生效；持久化未做 |
| 8 | 屏幕超时与唤醒联动 | 5b, 7 | **部分完成** 2026-12-05 | 熄屏/触摸唤醒已实现，抬腕唤醒待 5b |
| 9 | 秒表功能 | 1 | 未开始 | 秒表可用 |
| 10 | 文档同步与最终回归 | 全部 | 未开始 | 文档与代码一致 |
| 11 | 后台数据保存任务（EEPROM 唯一写入者） | 6 | **已完成** 2026-12-08 | 设置与校准改为异步落盘，68 项主机测试通过 |

**执行顺序建议调整：** Task 5b 必须排在 Task 4 之后（FIFO 积压会污染抬腕判定），Task 8 依赖 5b 与 7。

---

## 3. 死代码审计结论（依据 Keil map 文件）

判定方法：读取 `MDK-ARM/Project3_OVWatch/Project3_OVWatch.map` 中 `Removing Unused input sections` 段，筛选项目自有 `.o`（排除 `UserLib/`、`Drivers/`）。链接器已确认这些符号**没有任何可达引用**，不是"看起来没用"。

**进度：** 初始被丢弃的项目自有代码 **2656 字节**；清理 `lcd`/`soft_i2c`/`touch`/`bl24c02f` 后降至 **2368 字节**（提交 `bb8cf15`）。

### 3.1 建议直接删除（永不使用）

这些是移植/占位/早期设计残留，后续功能也不会用到。**状态列标 ✅ 的已在 `bb8cf15` 中删除。**

| 模块 | 符号 | 大小 | 位置 | 状态 |
|---|---|---:|---|---|
| `heartrate` | 15 个函数段 + `.data` 8 B | 1288 B | `BSP/Src/heartrate.c` | 待删（Task 2） |
| `ui_helpers` | 36 个 `_ui_*` 函数 + `scr_unloaded_delete_cb` | 686 B | `UI/ui_helpers.c` | 待删（Task 1） |
| `lcd` | `Lcd_DrawPixels` | 146 B | `BSP/Src/lcd.c` | ✅ 已删 |
| `lcd` | `Lcd_IsBusy` | 12 B | `BSP/Src/lcd.c` | ✅ 已删 |
| `soft_i2c` | `Soft_I2C_MutexDelete` | 22 B | `BSP/Src/soft_i2c.c` | ✅ 已删 |
| `touch` | `Touch_ReadRegister` / `Touch_WriteRegister` | 40 B | `BSP/Src/touch.c` | ✅ 已删 |
| `bl24c02f` | `BL24C02F_ProgramPage` / `BL24C02F_ReadPage` | 36 B | `BSP/Src/bl24c02f.c` | ✅ 已删 |
| `wdog` | `Wdog_Enable` / `Wdog_Feed` | 28 B | `BSP/Src/wdog.c` | 暂缓：看门狗方案未定 |
| `ui_navigation` | `UiNavigation_DestroyPage`（静态） | — | `User/Src/UI/ui_navigation.c` | 待删（Task 1） |
| `ui_navigation` | `UiNavigation_GetCurrentPage` | 12 B | `User/Src/UI/ui_navigation.c` | 待删（Task 1） |
| `ui_view` | `UiSensorView_UpdateHeartrate`（空函数） | 2 B | `User/Src/UI/ui_view.c` | 待删（Task 1） |
| `ui` | `ui_destroy` | 46 B | `UI/ui.c` | 待删（Task 1） |
| `task_sensor` | `TaskSensor_ConsumeMotion` | 32 B | 原 `Task/Src/task_sensor.c` | ✅ 已随 Task 5a 移除 |

**已删除合计：288 字节**（lcd 158 + soft_i2c 22 + touch 40 + bl24c02f 36 + task_sensor 32）。

### 3.2 保留但需说明（当前无引用，后续计划会用）

清理后 map 中仅剩这 5 个符号（已实测确认）：

| 符号 | 位置 | 保留理由 |
|---|---|---|
| `AHT_SoftReset` | `BSP/Src/aht21.c:192` | 传感器异常恢复入口，接入错误恢复时使用 |
| `Soft_I2C_BUSRecover` | `BSP/Src/soft_i2c.c` | I2C 总线死锁恢复，长时间运行必需 |
| `Touch_Sleep` / `Touch_Wakeup` | `BSP/Src/touch.c` | 与熄屏联动直接相关；本轮熄屏方案只关背光，深度休眠时使用 |
| `Lcd_DisplayPower` | `BSP/Src/lcd.c` | 与熄屏联动直接相关 |

### 3.3 明确的空壳文件

| 文件 | 内容 | 处理 |
|---|---|---|
| `User/Src/App/timer.c` | 仅 `#include` | 删除，由 `stopwatch.c` 取代 |
| `User/Inc/App/timer.h` | 仅头文件保护 | 删除 |
| `User/Src/App/heartrate_algorithm.c` | 仅 `#include` | 删除 |
| `User/Inc/App/heartrate_algorithm.h` | 仅头文件保护 | 删除 |
| `BSP/Src/heartrate.c` | 15 个函数全部未链接 | 删除 |

---

## 4. 任务详情

### Task 1: 清理 LVGL 移植层与 UI 生成的死代码

**Files:**
- Modify: `UI/ui_helpers.c`（删除 39 个未引用函数，只保留 `_ui_flag_modify`）
- Modify: `UI/ui_helpers.h`（删除对应声明）
- Modify: `UI/ui.c:41-53`（删除 `ui_destroy`）
- Modify: `User/Src/UI/ui_navigation.c:120-137`（删除 `UiNavigation_DestroyPage`）
- Modify: `User/Src/UI/ui_navigation.c:281-285` + `.h:36`（删除 `UiNavigation_GetCurrentPage`）
- Modify: `User/Src/UI/ui_view.c:207-209` + `User/Inc/UI/ui_view.h:13`（删除空壳心率刷新）
- Test: Keil 构建 + map 复核

**Interfaces:**
- Consumes: 无
- Produces: `ui_helpers.c` 清理后**只保留 `_ui_flag_modify` 一个函数**（`ui_Config.c:28`、`ui_Timer.c:34,35,56,57` 四处调用）。`_ui_keyboard_set_target`、`_ui_textarea_move_cursor`、`_ui_spinbox_step` 虽然有声明但无任何调用、链接器也未保留，一并删除。

- [ ] **Step 1: 确认当前引用面**

Run:
```powershell
Select-String -Path UI\*.c,UI\screens\*.c -Pattern '_ui_\w+\s*\(' | ForEach-Object { $_.Line.Trim() } | Sort-Object -Unique
```
Expected: 唯一被真正调用的只有 `_ui_flag_modify`（`ui_Config.c:28`、`ui_Timer.c:34,35,56,57`）。其余 39 个函数（含 `_ui_keyboard_set_target`、`_ui_textarea_move_cursor`、`_ui_spinbox_step`）虽在 `.h` 中声明，源码中无任何调用，链接器也未保留，一并删除。删除后 `ui_helpers.c` 只剩 `_ui_flag_modify` 一个函数。

- [ ] **Step 2: 从 `ui_helpers.c` 删除死函数**

删除 `UI/ui_helpers.c` 中除 `_ui_flag_modify` 外的全部函数体，保留文件头的 `#include "ui_helpers.h"`。同步删除 `UI/ui_helpers.h` 中对应声明与不再使用的 `#define _UI_*`。

- [ ] **Step 3: 删除 `ui_destroy`**

删除 `UI/ui.c:41-53` 整个函数。`UI/ui.h:68` 的 `void ui_destroy(void);` 一并删除。

- [ ] **Step 4: 删除导航层两个未用接口**

删除 `UiNavigation_DestroyPage`（`ui_navigation.c:120-137`）与 `UiNavigation_GetCurrentPage`（`ui_navigation.c:281-285`）；删除 `User/Inc/UI/ui_navigation.h:36` 的声明。

- [ ] **Step 5: 删除空壳心率刷新**

删除 `User/Src/UI/ui_view.c:207-209` 的函数体与 `User/Inc/UI/ui_view.h:13` 的声明。同时删除 `ui_view.c:18-19` 两个只服务于该函数的 `UI_SENSOR_HEARTRATE_*` 宏。

- [ ] **Step 6: 构建验证**

Run:
```powershell
cmd /c "D:\Keil5\UV4\UV4.exe -b MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_task01.log"
Get-Content tmp\build_task01.log
```
Expected: `0 Error(s)`，警告数从 24 降到 23（`ui_navigation.c` 的 unused 警告消失）。

- [ ] **Step 7: 提交**

```bash
git add UI/ui_helpers.c UI/ui_helpers.h UI/ui.c UI/ui.h User/Src/UI/ui_navigation.c User/Inc/UI/ui_navigation.h User/Src/UI/ui_view.c User/Inc/UI/ui_view.h
git commit -m "cleanup(ui): drop unused SquareLine helpers and dead navigation/view APIs"
```

---

### Task 2: 删除心率驱动整模块

**Files:**
- Delete: `BSP/Src/heartrate.c`、`BSP/Inc/heartrate.h`
- Delete: `User/Src/App/heartrate_algorithm.c`、`User/Inc/App/heartrate_algorithm.h`
- Modify: `MDK-ARM/Project3_OVWatch.uvprojx`（移除 `heartrate.c` 与 `heartrate_algorithm.c` 条目）

**Interfaces:**
- Consumes: 无
- Produces: 头文件搜索路径中不再存在 `heartrate.h`；后续心率功能需重新设计

- [ ] **Step 1: 确认无引用**

Run:
```powershell
Select-String -Path BSP\Src\*.c,Task\Src\*.c,User\Src\**\*.c,UI\*.c,UI\screens\*.c -Pattern 'heartrate\.h|HeartRate_' | ForEach-Object { $_.Path + ':' + $_.LineNumber }
```
Expected: 只有 `BSP/Src/heartrate.c` 自身命中。

- [ ] **Step 2: 删除文件并从工程移除**

```powershell
Remove-Item BSP\Src\heartrate.c, BSP\Inc\heartrate.h, User\Src\App\heartrate_algorithm.c, User\Inc\App\heartrate_algorithm.h
```
然后从 `MDK-ARM/Project3_OVWatch.uvprojx` 删除含 `<FileName>heartrate.c</FileName>` 与 `<FileName>heartrate_algorithm.c</FileName>` 的整个 `<File>` 块（各 4 行）。

- [ ] **Step 3: 构建验证**

Run: `cmd /c "D:\Keil5\UV4\UV4.exe -b MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_task02.log"`
Expected: `0 Error(s)`，警告数从 24 降到 20。`Program Size` 的 `Code` 应减少约 1.3 KB（实测 map 中被移除的心率代码为 1288 字节，另有 `.data` 8 字节）。

- [ ] **Step 4: 提交**

```bash
git add -A BSP/Src/heartrate.c BSP/Inc/heartrate.h User/Src/App/heartrate_algorithm.c User/Inc/App/heartrate_algorithm.h MDK-ARM/Project3_OVWatch.uvprojx
git commit -m "cleanup(heartrate): remove unused EM7028 driver and empty algorithm stubs"
```

---

### Task 3: 清理 BSP 零散死函数

> **状态：部分完成（2026-12-04，提交 `bb8cf15`）。**
>
> **已完成：** `lcd`（`Lcd_DrawPixels`、`Lcd_IsBusy`）、`soft_i2c`（`Soft_I2C_MutexDelete`）、`touch`（`Touch_ReadRegister`、`Touch_WriteRegister`）、`bl24c02f`（`BL24C02F_ProgramPage`、`BL24C02F_ReadPage`）。
>
> **未做：** `wdog`（`Wdog_Enable`、`Wdog_Feed`）——看门狗整体方案未定，暂不裁剪，留待真正启用看门狗时一并处理。
>
> **已提前完成：** `TaskSensor_ConsumeMotion` 的删除随 Task 5a 的 TaskMotion 拆分一并完成。
>
> **实测结果：** `0 Error(s)`，24 警告（与基线一致）。链接器丢弃的项目代码由 2656 字节降至 **2368 字节**，`Code` 保持 163528 不变——证实删除的确实是已被链接器丢弃的死代码，零运行时影响。

**Files:**
- Modify: `BSP/Src/lcd.c`（删除 `Lcd_DrawPixels`、`Lcd_IsBusy`）
- Modify: `BSP/Inc/lcd.h:113,116`（删除对应声明）
- Modify: `BSP/Src/soft_i2c.c:220-229`（删除 `Soft_I2C_MutexDelete`）
- Modify: `BSP/Inc/soft_i2c.h:29`
- Modify: `BSP/Src/touch.c`（删除 `Touch_ReadRegister`、`Touch_WriteRegister`）
- Modify: `BSP/Inc/touch.h:106-107`
- Modify: `BSP/Src/bl24c02f.c`（删除 `BL24C02F_ProgramPage`、`BL24C02F_ReadPage`）
- Modify: `BSP/Inc/bl24c02f.h:22,24`
- Modify: `BSP/Src/wdog.c`（删除 `Wdog_Enable`、`Wdog_Feed`）— **本轮未做**
- Modify: `BSP/Inc/wdog.h:11-12` — **本轮未做**
- Modify: `Task/Src/task_sensor.c:195-204`（删除 `TaskSensor_ConsumeMotion`）— 已随 Task 5a 完成
- Modify: `Task/Inc/task_sensor.h:22` — 已随 Task 5a 完成
- Test: Keil 构建

**Interfaces:**
- Consumes: Task 1、Task 2 已完成
- Produces: `lcd.h` 保留 `Lcd_DrawPixelsAsync` / `Lcd_WaitReady`；`soft_i2c.h` 保留三个事务接口；`touch.h` 保留 `Touch_Read`/`Touch_GetGesture`/`Touch_GetFingerNum` 与校准接口；`bl24c02f.h` 保留 `Init`/`Program`/`Read`

- [x] **Step 1: 逐个确认无引用**

对每个待删符号执行：
```powershell
Select-String -Path BSP\Src\*.c,BSP\Inc\*.h,Task\Src\*.c,Task\Inc\*.h,User\Src\**\*.c,UI\*.c,UI\screens\*.c -Pattern '\bLcd_DrawPixels\b|\bLcd_IsBusy\b|\bSoft_I2C_MutexDelete\b|\bTouch_ReadRegister\b|\bTouch_WriteRegister\b|\bBL24C02F_ProgramPage\b|\bBL24C02F_ReadPage\b|\bWdog_Enable\b|\bWdog_Feed\b|\bTaskSensor_ConsumeMotion\b'
```
Expected: 每个符号只在自己定义的 `.c`/`.h` 中命中。
实测：7 个 BSP 符号均只在定义处 + 声明处命中，无第三处引用。

- [x] **Step 2: 删除实现与声明**

按 Files 列表逐项删除，注意 `lcd.c` 删除 `Lcd_DrawPixels` 后 `LCD_DMA_MAX_BYTES` 仍被 `Lcd_DrawPixelsAsync` 使用，不要删该宏。

- [x] **Step 3: 构建验证**

Run: `cmd /c "D:\Keil5\UV4\UV4.exe -b MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_task03.log"`
Expected: `0 Error(s)`，20 警告不变。
实测：`0 Error(s)`，24 警告（Task 1/2 未执行，故仍含心率 3 条 + 导航 1 条）。

- [x] **Step 4: 提交**

实际提交：`bb8cf15 cleanup(bsp,task): drop unused lcd/i2c/touch/eeprom wrappers and split TaskMotion`

---

### Task 4: 修复 MPU FIFO 读取策略

**Files:**
- Modify: `BSP/Src/mpu6050.c:283-316`（`MPU_DMP_GetData` 内部改为循环排空 FIFO）
- Modify: `BSP/Inc/mpu6050.h`（新增 `MPU_DMP_DrainFifo` 声明）
- Modify: `Task/Src/task_sensor.c:78-94`（TaskMotion 调用排空接口）

**Interfaces:**
- Consumes: `MPU_DMP_GetData(MPU_RawData_t *, MPU_AttitudeData_t *)` 现有签名
- Produces:
  - `Sensor_Status_t MPU_DMP_DrainFifo(MPU_RawData_t *latest_raw, MPU_AttitudeData_t *latest_attitude, uint16_t max_packets);`
  - 返回值：读到至少 1 包返回 `SENSOR_OK`；FIFO 空返回 `SENSOR_ERR_NOT_READY`；I2C 错误返回 `MPU_ERR_FIFO_READ`

- [ ] **Step 1: 写失败测试用例（主机桩）**

在 `tmp/mpu_fifo_test.c` 建立桩函数模拟 `mpu_read_fifo_stream`：第一次返回 5 包、第二次返回 0 包。断言 `MPU_DMP_DrainFifo()` 只调用一次底层读取、输出最后一包的姿态、且 `max_packets` 生效。

- [ ] **Step 2: 运行确认失败**

Run: `gcc -I BSP/Inc -I tmp/stub tmp/mpu_fifo_test.c -o tmp/mpu_fifo_test.exe`
Expected: 链接失败，提示 `MPU_DMP_DrainFifo` 未定义。

- [ ] **Step 3: 实现排空接口**

在 `mpu6050.c` 增加：
```c
Sensor_Status_t MPU_DMP_DrainFifo(MPU_RawData_t *latest_raw,
                                  MPU_AttitudeData_t *latest_attitude,
                                  uint16_t max_packets);
```
实现要点：在**一次** `MPU_Lock()` 内循环调用 `dmp_read_fifo`，直到返回 `-1`（无数据）或达到 `max_packets`；每包覆盖 `latest_*`，最终只输出最后一包；释放锁后按"是否读到过数据"决定返回值。禁止在循环内反复加解锁。

- [ ] **Step 4: 运行测试确认通过**

Run: `tmp\mpu_fifo_test.exe`
Expected: `all mpu fifo drain tests passed`

- [ ] **Step 5: 切换到新接口**

`Task/Src/task_sensor.c` 的 `TaskMotion` 改为调用 `MPU_DMP_DrainFifo(&motion_data, NULL, 8U)`，仍用 `xQueueOverwrite` 发布最新值。

- [ ] **Step 6: 构建验证**

Run: `cmd /c "D:\Keil5\UV4\UV4.exe -b MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_task04.log"`
Expected: `0 Error(s)`

- [ ] **Step 7: 提交**

```bash
git add BSP/Src/mpu6050.c BSP/Inc/mpu6050.h Task/Src/task_sensor.c
git commit -m "fix(mpu): drain DMP FIFO per wake instead of one packet"
```

---

### Task 5a: 拆分 TaskMotion（仅数据搬运，不含运动逻辑）

> **状态：已完成（2026-12-04，提交 `bb8cf15`）。**

**Files:**
- Create: `Task/Src/task_motion.c`、`Task/Inc/task_motion.h`
- Modify: `Task/Src/task_sensor.c`（移除 `TaskMotion`、`s_motion_queue`、`TaskSensor_ConsumeMotion`、MPU 相关 include）
- Modify: `Task/Inc/task_sensor.h`（移除 `TASK_SENSOR_MPU_READY` 与 `TaskSensor_ConsumeMotion` 声明）
- Modify: `Task/Src/task_init.c`（改为 `TaskMotion_Create(mpu_ready)`）
- Modify: `MDK-ARM/Project3_OVWatch.uvprojx`（`task_motion.c` 加入 `Application/User/Task` 组）
- Test: Keil 构建 + map 复核

**Interfaces:**
- Consumes: `MPU_DMP_GetData(MPU_RawData_t *, MPU_AttitudeData_t *)`
- Produces:
  - `bool TaskMotion_Create(bool mpu_ready);` — MPU 未就绪时直接返回 `true`（不创建任务，不视为失败）
  - `bool TaskMotion_ConsumeRaw(MPU_RawData_t *data);` — 非阻塞消费最新原始数据

**本阶段明确不做：** 抬腕判定、静止判定、计步、姿态角输出。任务体内只有一个"读一帧 → 覆盖写入单槽队列"的循环。

- [x] **Step 1: 创建 `task_motion.h` 与 `task_motion.c`**

`task_motion.c` 内容：`s_motion_queue` 单槽队列 + `TaskMotion` 周期任务（`TASK_MOTION_PERIOD_MS`，20 ms）+ `TaskMotion_Create` + `TaskMotion_ConsumeRaw`。创建失败时上报诊断码 7（队列）/ 8（任务）。

- [x] **Step 2: 从 `task_sensor.c` 剥离 MPU 部分**

删除 `s_motion_queue` 声明、`TaskMotion` 函数体、`TaskSensor_ConsumeMotion` 实现，以及 `TaskSensor_Create` 中的 `mpu_ready` 分支与 `motion_task` 句柄。

- [x] **Step 3: 更新 `task_sensor.h`**

移除 `TASK_SENSOR_MPU_READY` 宏与 `TaskSensor_ConsumeMotion` 声明；移除对 `mpu6050.h` 的 include。

- [x] **Step 4: 接入 `task_init.c`**

`MPU_DMP_Init()` 成功后置 `mpu_ready = true`（不再写入 `sensor_ready_flags`）；在 `TaskSensor_Create()` 之后调用 `(void)TaskMotion_Create(mpu_ready);`。

- [x] **Step 5: 构建验证**

Run: `cmd /c "D:\Keil5\UV4\UV4.exe -r MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_task05a.log"`
Expected: `0 Error(s)`，24 警告（与基线一致）。
实测：`0 Error(s)`，24 警告，`Code` 163528 → **163548**（+20 字节，新任务包装函数开销）。

- [x] **Step 6: 确认链接结果**

Run: `Select-String -Path MDK-ARM\Project3_OVWatch\Project3_OVWatch.map -SimpleMatch 'task_motion.o'`
Expected: `task_init.o(i.TaskInit) refers to task_motion.o(i.TaskMotion_Create)`，即新任务确实接入；`TaskMotion_ConsumeRaw` 当前无消费方属预期（尚未实现运动逻辑）。

- [x] **Step 7: 提交**

实际提交：`bb8cf15 cleanup(bsp,task): drop unused lcd/i2c/touch/eeprom wrappers and split TaskMotion`

---

### Task 5b: 实现运动判定逻辑（后续，尚未开始）

> **状态：未开始。** 依赖 Task 5a 已完成。

前提：Task 4（FIFO 排空）完成后，`TaskMotion` 才能拿到不抖动的姿态序列；否则抬腕判定会被 FIFO 积压污染。

**Files:**
- Modify: `Task/Src/task_motion.c`（在现有任务体内增加状态机调用）
- Modify: `Task/Inc/task_motion.h`（新增事件与姿态消费接口）
- Modify: `Task/Inc/config.h`（新增判定阈值）
- Modify: `Task/Src/task_display.c`（消费抬腕事件）
- Test: 主机桩测试 + Keil 构建

**Interfaces:**
- Consumes: `MPU_DMP_GetData` 的 `attitude` 输出（当前传 `NULL`，需改为传入实参）
- Produces:
  - `bool TaskMotion_ConsumeWristEvent(void);`
  - `bool TaskMotion_GetLatestAttitude(MPU_AttitudeData_t *attitude);`

**状态机规则：**
- 抬腕判定：`pitch ∈ [-45°, -5°]` 且 `|roll| < 45°` 连续保持 ≥ 3 个采样（60 ms），且此前处于"非抬腕"状态。
- 静止判定：加速度模长波动低于阈值且三轴陀螺角速度绝对值均 < 8 °/s 持续 1 s。
- 每次抬腕只产生一次事件；回到非抬腕状态才能再次触发。

- [ ] **Step 1: 写状态机单元测试（7 个用例）**

`tmp/wrist_state_test.c`：平静、正确抬腕、角度到位但抖动、连续两次抬腕、久坐不动、快速挥手、倒置。

- [ ] **Step 2: 运行确认失败**
- [ ] **Step 3: 实现 `WristState_Update()` 纯函数 + 任务接线**
- [ ] **Step 4: 运行确认通过**
- [ ] **Step 5: 构建验证 + 上板验证误唤醒率**
- [ ] **Step 6: 提交**

---

### Task 6: 配置持久化（EEPROM 单页槽）

> **状态：已完成（2026-12-07，未提交）。**
>
> 实际实现与本任务原始设计有差异，以实际代码为准：
> - 记录地址 `0x10`、长度 16 字节不变，但魔数为 `'W' 'S'`（原计划 `'A' 'S'`）。
> - 记录布局：`[0..1]魔术 [2]版本 [3]负载长度 [4]flags [5]亮度 [6]亮屏时间索引 [7..13]保留 [14..15]CRC`。
>   CRC 覆盖 0–13，放在 14–15（原计划 CRC 在 0x0E）。
> - 抬腕亮屏本轮只保存开关值，尚无消费者（Task 5b 未做）。
> - 保存时机为「离开设置页时写一次」，由 `UiNavigation_LoadPage()` 入口统一落盘。
> - 新增 `User/Src/App/eeprom_record.c` 作为公共记录工具；触摸校准也迁移到 `User/Src/App/touch_cal.c` 并共用该工具。
> - EEPROM 分区表：`0x00` 触摸校准、`0x10` 显示设置、`0x20` 起预留。
>
> 详见开发记录 2.15 / 2.16。
> 2026-12-08 起实际写入已移交 `TaskDatasave` 后台任务，`AppSettings_Flush()` 只负责构建与校验，不再由显示任务直接调用（见开发记录 2.17）。

**Files:**
- Create: `User/Inc/App/app_settings.h`、`User/Src/App/app_settings.c`
- Modify: `BSP/Inc/bl24c02f.h`（新增配置区地址常量，明确与触摸校准不重叠）
- Modify: `Task/Src/task_init.c`（初始化后调用 `AppSettings_Load()`）
- Modify: `MDK-ARM/Project3_OVWatch.uvprojx`（新增 `app_settings.c` 到 `Application/User/App`）
- Test: 主机桩测试 + Keil 构建

**Interfaces:**
- Consumes: `BL24C02F_Program` / `BL24C02F_Read`
- Produces:
  - `void AppSettings_LoadDefaults(AppSettings_t *settings);`
  - `bool AppSettings_Load(AppSettings_t *settings);` — 记录无效时写入默认值并返回 `false`
  - `bool AppSettings_Save(const AppSettings_t *settings);` — 写入后回读比较
  - `const AppSettings_t *AppSettings_Get(void);` — 返回只读缓存指针
  - `bool AppSettings_SetBrightness(uint8_t percent);` 等 setter，内部置"脏"标志

**记录格式（固定 16 字节，地址 `0x10`）：**

| 偏移 | 长度 | 内容 |
|---|---|---|
| 0x00 | 2 | 魔数 `AS`（0x41, 0x53） |
| 0x02 | 1 | 版本号 `1` |
| 0x03 | 1 | 亮度 0–100 |
| 0x04 | 1 | 熄屏超时索引 0–4（5/10/15/30/60 s） |
| 0x05 | 1 | 抬腕亮屏 0/1 |
| 0x06 | 1 | 屏幕常亮 0/1 |
| 0x07 | 1 | 保留 |
| 0x08 | 2 | 秒表保留字段 |
| 0x0A | 4 | 保留 |
| 0x0E | 2 | CRC16（CCITT-FALSE，覆盖 0x00–0x0D） |

- [ ] **Step 1: 写持久化测试**

`tmp/app_settings_test.c` 用内存映射模拟 EEPROM：断言默认值、往返一致、CRC 损坏时回落默认、亮度越界被拒绝、`0x00–0x0F` 触摸记录不被读写触碰。

- [ ] **Step 2: 运行确认失败**

Run: `gcc -I User/Inc/App -I tmp/stub tmp/app_settings_test.c -o tmp/app_settings_test.exe`
Expected: 链接失败。

- [ ] **Step 3: 实现**

在 `app_settings.c` 实现结构与四个接口；CRC 复用 `touch.c` 相同算法（多项式 0x1021、初值 0xFFFF、不反射）。`AppSettings_Save` 只在"脏"时写，写完 `vTaskDelay(pdMS_TO_TICKS(BL24C02F_WRITE_CYCLE_MS))` 后回读。

- [ ] **Step 4: 运行测试确认通过**

Run: `tmp\app_settings_test.exe`
Expected: `all app settings tests passed`

- [ ] **Step 5: 接入启动流程**

`task_init.c` 在 `BL24C02F_Init()` 之后调用 `AppSettings_Load()`；加载失败时调用 `UiDebug_ReportError(100U)` 并在后台任务中重新用默认值保存。亮度立即通过 `Lcd_SetBacklightPercent()` 应用。

- [ ] **Step 6: 构建验证**

Run: `cmd /c "D:\Keil5\UV4\UV4.exe -b MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_task06.log"`
Expected: `0 Error(s)`

- [ ] **Step 7: 提交**

```bash
git add User/Inc/App/app_settings.h User/Src/App/app_settings.c BSP/Inc/bl24c02f.h Task/Src/task_init.c MDK-ARM/Project3_OVWatch.uvprojx
git commit -m "feat(settings): persist brightness, timeout and wrist toggle in EEPROM"
```

---

### Task 7: 设置页业务接线

**Files:**
- Create: `User/Inc/UI/ui_settings_view.h`、`User/Src/UI/ui_settings_view.c`
- Modify: `UI/screens/ui_Config.c`（`ui_event_ConfigSwitch1` 改用 `UiSettingsView_OnSwitchChanged`；删除错误的下拉框可点击切换）
- Modify: `UI/screens/ui_Config.h`
- Modify: `User/Src/UI/ui_navigation.c`（进入 Config 页时调用 `UiSettingsView_Load()`）
- Modify: `MDK-ARM/Project3_OVWatch.uvprojx`
- Test: Keil 构建 + 上板验证清单

**Interfaces:**
- Consumes: `AppSettings_*`（Task 6）
- Produces:
  - `void UiSettingsView_Load(void);` — 从 `AppSettings_Get()` 同步到控件
  - `void UiSettingsView_OnBrightnessChanged(lv_event_t *event);`
  - `void UiSettingsView_OnTimeoutChanged(lv_event_t *event);`
  - `void UiSettingsView_OnWristToggled(lv_event_t *event);`
  - `void UiSettingsView_OnAlwaysOnToggled(lv_event_t *event);`

- [ ] **Step 1: 修正 `ui_Config.c` 的错误绑定**

删除 `ui_event_ConfigSwitch1` 中对 `ui_ConfigDropdown0` 的 `_ui_flag_modify`（该绑定把"屏幕常亮"开关接到了下拉框可点击属性，语义错误）。改为四个真实回调：`ui_ConfigSwitch0`（抬腕）、`ui_ConfigSwitch1`（常亮）、`ui_ConfigDropdown0`（亮屏时间）、`ui_Slider1`（亮度）。

- [ ] **Step 2: 实现 `ui_settings_view.c`**

每个回调：读控件值 → 调对应 `AppSettings_SetXxx()` → 不立即写 EEPROM（置脏）。亮度变化同时调用 `Lcd_SetBacklightPercent()` 即时预览。`ui_ConfigLabel4`（当前显示 `50%`）随滑块更新。

- [ ] **Step 3: 进入/离开页面同步**

`UiNavigation_LoadPage()` 进入 Config 时调用 `UiSettingsView_Load()`；`UiNavigation_Back()` 离开 Config 时调用一次 `AppSettings_Flush()` 落盘（新增该接口，内部只写一次）。

- [ ] **Step 4: 构建验证**

Run: `cmd /c "D:\Keil5\UV4\UV4.exe -b MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_task07.log"`
Expected: `0 Error(s)`

- [ ] **Step 5: 上板验证**

1. 亮度滑块拖到 20% → 屏幕立即变暗；
2. 返回再进设置页 → 滑块仍在 20%；
3. 断电重启 → 仍是 20%；
4. 亮屏时间改 5s → 首页 5s 后熄屏；
5. 抬腕开关打开 → 抬腕亮屏；关闭 → 不亮。

- [ ] **Step 6: 提交**

```bash
git add User/Inc/UI/ui_settings_view.h User/Src/UI/ui_settings_view.c UI/screens/ui_Config.c UI/screens/ui_Config.h User/Src/UI/ui_navigation.c User/Inc/UI/ui_navigation.h MDK-ARM/Project3_OVWatch.uvprojx
git commit -m "feat(ui): wire config page switches and slider to persisted settings"
```

---

### Task 8: 屏幕超时与唤醒联动

**Files:**
- Create: `User/Inc/App/app_power.h`、`User/Src/App/app_power.c`
- Modify: `Task/Src/task_display.c`（主循环调用 `AppPower_Tick()`，消费抬腕事件）
- Modify: `Task/Src/task_input.c`（收到触摸时报告活动）
- Modify: `Task/Inc/config.h`（新增背光/超时常量）
- Modify: `MDK-ARM/Project3_OVWatch.uvprojx`
- Test: 上板验证清单

**Interfaces:**
- Consumes: `AppSettings_Get()`、`TaskMotion_ConsumeWristEvent()`、`TaskInput_GetTouchState()`
- Produces:
  - `void AppPower_Init(void);`
  - `void AppPower_NotifyActivity(void);` — 触摸/按键活动
  - `void AppPower_OnWristEvent(void);` — 抬腕事件
  - `void AppPower_Tick(uint32_t now_ms);` — 显示任务每轮调用
  - `bool AppPower_IsScreenOn(void);`

**行为规则：**
- 超时时间取自 `AppSettings_Get()->timeout_index`，映射 {5,10,15,30,60} 秒。
- 屏幕常亮为真时永不息屏。
- 熄屏动作：`Lcd_SetBacklightPercent(0)` + 保留触摸采样（不调用 `Touch_Sleep`）。
- 唤醒源：触摸按下、抬腕事件。唤醒后亮度恢复为配置值。
- 熄屏期间触摸必须只用于唤醒，不能穿透到页面控件：`AppPower_Tick()` 在刚唤醒的那一轮返回一个"消费触摸"标志，`TaskDisplay` 据此调用 `lv_port_indev_cancel_press()`。

- [ ] **Step 1: 实现状态机**

`AppPower_Tick()` 内部维护 `last_activity_ms`、`screen_on`。`now_ms` 用 `xTaskGetTickCount() * portTICK_PERIOD_MS` 传入，避免在 LVGL 上下文里直接读 tick。

- [ ] **Step 2: 接入触摸与抬腕**

`task_input.c` 在 `Touch_Read()` 成功且 `finger_count != 0` 时调 `AppPower_NotifyActivity()`。`task_display.c` 每轮先判断 `TaskMotion_ConsumeWristEvent()`，为真则 `AppPower_OnWristEvent()`。

- [ ] **Step 3: 构建验证**

Run: `cmd /c "D:\Keil5\UV4\UV4.exe -b MDK-ARM/Project3_OVWatch.uvprojx -j0 -o tmp\build_task08.log"`
Expected: `0 Error(s)`

- [ ] **Step 4: 上板验证（对应 Review Focus 1、2）**

1. 手表静置桌面 60 s → 按设定时间熄屏，期间不误唤醒；
2. 正常走路 5 分钟 → 记录误唤醒次数，应 < 3 次；
3. 熄屏后点击屏幕 → 立即亮屏，且该次点击不触发任何控件；
4. 熄屏后抬腕 → 立即亮屏；
5. 熄屏/亮屏循环 50 次 → 不出现背光卡死或触摸失效。

- [ ] **Step 5: 提交**

```bash
git add User/Inc/App/app_power.h User/Src/App/app_power.c Task/Src/task_display.c Task/Src/task_input.c Task/Inc/config.h MDK-ARM/Project3_OVWatch.uvprojx
git commit -m "feat(power): screen timeout with touch and wrist-raise wake"
```

---

### Task 9: 秒表功能

**Files:**
- Create: `User/Inc/App/stopwatch.h`、`User/Src/App/stopwatch.c`
- Create: `User/Inc/UI/ui_stopwatch_view.h`、`User/Src/UI/ui_stopwatch_view.c`
- Modify: `UI/ui_events.c`（实现 `StartCounting`/`StopCounting`/`RestCount`/`MarkOnce`）
- Modify: `Task/Src/task_display.c`（每轮调用 `UiStopwatchView_Tick()`）
- Modify: `MDK-ARM/Project3_OVWatch.uvprojx`
- Delete: `User/Src/App/timer.c`、`User/Inc/App/timer.h`
- Test: 主机桩测试 + 上板验证

**Interfaces:**
- Consumes: `xTaskGetTickCount()`
- Produces:
  - `void Stopwatch_Init(void);`
  - `void Stopwatch_Start(void);`
  - `void Stopwatch_Pause(void);`
  - `void Stopwatch_Reset(void);`
  - `void Stopwatch_Mark(void);` — 记录一次计次
  - `bool Stopwatch_IsRunning(void);`
  - `uint32_t Stopwatch_GetElapsedMs(void);`
  - `uint32_t Stopwatch_GetLapMs(void);` — 距离上一次计次的时间
  - `uint8_t Stopwatch_GetLapCount(void);`
  - `void UiStopwatchView_Tick(void);` — 刷新 `ui_TimerLabel`（主计时）与 `ui_FlagLabel`（计次列表）
  - 秒表页显示三个时间：`ui_TimerLabel` 显示总时长；`ui_FlagLabel` 每行显示"计次序号 + 单次时间"；`ui_CntLabel` 与 `ui_SignletimeLabel`/`ui_AlltimeLabel` 是表头文案，不动态改写。

**时间格式：** `MM:SS:mmm`（与 `ui_TimerLabel` 的静态文本 `99:59:59:999` 布局兼容，实际显示 `mm:ss:mmm`）。

- [ ] **Step 1: 写秒表状态机测试**

`tmp/stopwatch_test.c` 用可注入的时间源测试：启动→1000 ms 后 elapsed=1000、暂停→继续累计、复位清零、3 次计次顺序与 `lap_ms` 差值正确、暂停期间计次不改变 elapsed。

- [ ] **Step 2: 运行确认失败**

Run: `gcc -I User/Inc/App -I tmp/stub tmp/stopwatch_test.c -o tmp/stopwatch_test.exe`
Expected: 链接失败。

- [ ] **Step 3: 实现秒表**

用"累计毫秒 + 本段起始 tick"双变量实现，避免每轮累加误差。暂停时把本段并入累计。

- [ ] **Step 4: 运行测试确认通过**

Run: `tmp\stopwatch_test.exe`
Expected: `all stopwatch tests passed`

- [ ] **Step 5: 接线 UI**

`UI/ui_events.c` 四个空函数改为调用 `Stopwatch_Start/Pause/Reset/Mark`；`ui_stopwatch_view.c` 的 `UiStopwatchView_Tick()` 按 `elapsed_ms` 刷新主标签，按最后 3 条计次刷新 `ui_FlagLabel`（多行文本）。开始/暂停按钮的显隐逻辑保留在 `ui_Timer.c` 生成代码中不动。

- [ ] **Step 6: 构建验证**

Run: `cmd /c "D:\Keil5\UV4\UV4.exe -b MDK-ARM/Project3_OVWatch.uvprojx -j0 -o tmp\build_task09.log"`
Expected: `0 Error(s)`

- [ ] **Step 7: 上板验证**

1. 启动后标签每秒递增，格式正确；
2. 暂停后数值停止，再次启动继续累计；
3. 复位后归零且计次清空；
4. 计次时 `FlagLabel` 追加一行，滚动可见；
5. 停留 10 分钟不漂移（与手机秒表对比误差 < 200 ms）。

- [ ] **Step 8: 提交**

```bash
git add User/Inc/App/stopwatch.h User/Src/App/stopwatch.c User/Inc/UI/ui_stopwatch_view.h User/Src/UI/ui_stopwatch_view.c UI/ui_events.c Task/Src/task_display.c MDK-ARM/Project3_OVWatch.uvprojx
git rm User/Src/App/timer.c User/Inc/App/timer.h
git commit -m "feat(stopwatch): implement stopwatch state machine and wire timer page"
```

---

### Task 10: 文档同步与最终回归

**Files:**
- Modify: `Docs/OV-Watch_Development_Notes.md`
- Modify: `Docs/UI_Debug_Usage.md`（新增诊断码 100）
- Modify: `tmp/audit_map_unused.py`（保留为审计工具，移入 `Docs/`）

**Interfaces:**
- Consumes: 全部前序任务
- Produces: 文档与代码一致

- [ ] **Step 1: 运行一次完整重建**

Run:
```powershell
cmd /c "D:\Keil5\UV4\UV4.exe -r MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_final.log"
Get-Content tmp\build_final.log | Select-String 'Program Size|Error\(s\)|Warning\(s\)'
```
Expected: `0 Error(s)`，记录新的 `Code/RO-data/RW-data/ZI-data`。

- [ ] **Step 2: 重新导出未引用符号清单**

Run: `python tmp\audit_map_unused.py`
Expected: 只剩第 3.2 节"保留"的 5 个符号（`AHT_SoftReset`、`Soft_I2C_BUSRecover`、`Touch_Sleep`、`Touch_Wakeup`、`Lcd_DisplayPower`）。若有新增，说明任务实现中产生了新死代码，需回补。

- [ ] **Step 3: 更新开发记录**

必须修正以下已过时内容：
- 1.3 构建状态：换成 Step 1 的新数字；
- 2.1：双缓冲从"10 行"改为"20 行"，内存 9600 → 19200 字节；
- 2.3 任务表：新增 TaskMotion，修正 TaskSensor 职责；
- 2.8：`Barometer_Init/Read` 更正为 `SPL06_Init/SPL06_Read`，删除"尚未接入"字样；
- 2.12：ZI-data 由 87848 更新为实际值；
- 新增第 2.13 节记录配置持久化 / 电源管理 / 秒表；
- 五、后续计划：删除已完成项。

- [ ] **Step 4: 提交**

```bash
git add Docs/OV-Watch_Development_Notes.md Docs/UI_Debug_Usage.md
git commit -m "docs: sync development notes with dead-code cleanup and new features"
```

---

## 5. 回滚策略

每个任务独立提交，单独 revert 不影响其他任务。Task 6 引入的 EEPROM 配置区若需回退，`AppSettings_Load()` 会因魔数不匹配自动回落默认值，无需格式化 EEPROM。

## 6. 不做的事（明确排除）

- 不接入 EM7028 心率、LSM303 指南针、电池 ADC、蓝牙、看门狗。
- 不重构 `UI/screens/ui_*.c` 的生成代码结构（只改必要的事件绑定）。
- 不调整任务优先级与栈大小（除非上板出现栈溢出证据）。
- 不引入新的 FreeRTOS 软件定时器（`configUSE_TIMERS` 保持 0）。
