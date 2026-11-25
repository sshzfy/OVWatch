# Findings & Decisions: OV-Watch 复刻分析

## Requirements

- 用户目标：分析 `D:\Data\OV-Watch-main\Software\OV_Watch` 的任务规划，并规划如何复刻。
- 需要分清两层“任务”：
  1. 项目执行层的 WBS/里程碑；
  2. 固件运行层的 FreeRTOS 任务划分。
- 复刻应尽量保留原工程的分层思想，但不必照搬其全部任务和全局变量。

## Research Findings

### 原工程组成

- `Software/OV_Watch`：主 APP，包含 BSP、Core、User、SYSTEM、Middlewares。
- `Software/IAP_F411`：独立 Bootloader 工程。
- `Hardware/`：V2.4 核心板和底板原理图、Gerber、LCEDA 工程。
- `3D Modle/`：前壳、后壳、按键 STL。
- `Firmware/`：预编译 Bootloader 和 APP 固件、烧录说明。

### 关键源码模块

| 模块 | 路径/内容 |
|---|---|
| 页面管理 | `User/Func/PageManager.c/.h` |
| 硬件数据中间层 | `User/Func/HWDataAccess.c/.h` |
| 事件通信 | `User/Func/pubsub.c/.h` |
| 任务初始化 | `User/Tasks/Src/user_TasksInit.c` |
| 硬件初始化任务 | `user_HardwareInitTask.c` |
| 按键任务 | `user_KeyTask.c` |
| 屏幕刷新任务 | `user_ScrRenewTask.c` |
| 传感器任务 | `user_SensUpdateTask.c` |
| 运行/休眠任务 | `user_RunModeTasks.c` |
| 充电页面任务 | `user_ChargCheckTask.c` |
| 消息/蓝牙任务 | `user_MessageSendTask.c` |
| 数据保存任务 | `user_DataSaveTask.c` |
| UI 页面 | `User/GUI_App/Screens/` |
| BSP 传感器 | MPU6050/eMPL、AHT21、LSM303、SPL06、EM7028 |
| 电源/看门狗 | `BSP/POWER`、`BSP/OWDG` |
| 存储 | `BSP/BL24C02/DataSave.c` |
| 蓝牙 | `BSP/KT6328/KT6328.c` |

### 原工程功能范围

- 1.69 寸 ST7789 显示屏、CST816 电容触摸。
- RTC 时间/日期、秒表、日历。
- AHT21 温湿度。
- MPU6050 姿态、计步、抬腕亮屏。
- EM7028 心率（PPG）；血氧在 README 中标注尚未完成。
- LSM303 指南针、SPL06 气压/海拔。
- BL24C02 EEPROM 保存设置和步数。
- 电量、充电、休眠、关机、RTC 唤醒。
- KT6368A 蓝牙串口协议，支持数据上报和时间设置。
- 计算器、2048、记忆游戏。
- V2.4 增加 Bootloader、分区、Ymodem 蓝牙 IAP。

### 原工程任务划分的优缺点

**优点**

- 硬件初始化、UI、按键、传感器、休眠、充电、通信、存储职责分离。
- `HWDataAccess` 将硬件访问与 UI/APP 解耦。
- `PageManager` 统一管理页面栈，适合多层菜单和返回逻辑。

**问题**

- 任务数量多，栈和调度开销大，任务间依赖不易追踪。
- 多个任务共享 `HWInterface`，需要严格的锁和生命周期规则。
- 部分场景使用 `vTaskSuspendAll()` 保护长流程，会影响实时性。
- UI 页面回调与页面栈状态容易不一致，原工程已经出现过导航状态绕过问题。
- 蓝牙、传感器、电源等模块失败时缺少统一的错误上报和降级策略。

### 当前复刻工程发现

- 当前 `Task/` 只有 `task_touch.c` 和 `task_display.c` 两个任务。
- 当前 `UI/` 已有 Home、Setting、Environment、Heartrate、Timer、Calendar、Bluetooth、Compass、Config、Info 页面。
- 当前 `BSP/` 已有 LCD、触摸、软件 I2C、MPU6050、AHT21、延时和调试模块。
- 当前开发记录显示：显示、LVGL、触摸、页面导航、MPU6050/DMP、AHT21 已做基础验证。
- 当前开发记录列出的后续重点：TaskSensor、TaskMotion、手腕状态、RTC 显示、电池/电源、蓝牙/心率。
- 当前 `git status` 存在未提交修改，进入下一阶段前应先建立基线提交或至少导出补丁。

## Technical Decisions

| Decision | Rationale |
|---|---|
| 第一轮按 V2.3.2 的 P0 核心子集复刻 | 先避免 Bootloader 分区、升级协议和失败恢复带来的额外复杂度 |
| V2.4 的 Bootloader/IAP 作为独立里程碑 | 需要先冻结 APP 大小、Flash 分区和链接脚本 |
| RTOS 任务合并为 7~9 个职责型任务 | 保留解耦，同时控制 RAM 和调度复杂度 |
| UI 单线程、数据快照、事件驱动 | LVGL 非线程安全，快照能减少共享状态竞态 |
| 先闭环“传感器 -> 服务 -> AppState -> UI” | 比继续堆页面更能尽早暴露系统集成问题 |
| 每个驱动先做自检，再做业务集成 | 硬件问题不应被 UI 或算法问题掩盖 |
| 先做 24 小时长稳和低功耗基线，再优化 | 可量化判断后续改动是否引入回归 |

## Open Questions

1. 第一轮目标是“能用的手表”还是“尽量完整还原 V2.4”？（建议先做 V2.3.2 的 P0 子集）
2. 当前硬件是否已经完成焊接和电源验证？
3. 是否保留 NFC/卡包和游戏等非核心页面？
4. 心率算法准备使用原工程库、自己实现峰值检测，还是先只采原始 PPG？
5. 蓝牙 IAP 是否是第一轮硬性要求？
6. 目标外壳和电池是否已经确定，是否会反向限制 PCB 和功耗设计？

## Resources

- 原工程 README：`D:\Data\OV-Watch-main\README.md`
- 原工程 APP：`D:\Data\OV-Watch-main\Software\OV_Watch`
- 原工程 Bootloader：`D:\Data\OV-Watch-main\Software\IAP_F411`
- 原工程硬件：`D:\Data\OV-Watch-main\Hardware`
- 原工程固件和烧录说明：`D:\Data\OV-Watch-main\Firmware\README.md`
- 当前开发记录：`D:\Code\Keil\Project3_OVWatch\Docs\OV-Watch_Development_Notes.md`
- 当前计划：`D:\Code\Keil\Project3_OVWatch\task_plan.md`

## Visual Findings

- 功能表显示：V2.3 具备触摸、蓝牙、温度、湿度、心率、海拔、抬腕亮屏、计算器、秒表；无线升级从 V2.4 才开始。
- 软件架构图显示：Application 层包含 Boot、Tasks、UI App、PageManager；Middleware 层包含 CMSIS-OS、FreeRTOS、LVGL；Driver 层包含 HAL、BSP、HWAccess。
- 存储布局图显示：BOOT 位于 `0x08000000`，Flag 位于 `0x08008000`，APP 位于 `0x0800C000`；做 Bootloader 时必须同步修改 APP 链接地址和向量表偏移。