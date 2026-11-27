# OV-Watch 复刻项目开发记录

> 本文件记录项目当前实现状态、开发进度、遇到的问题与修改方案，作为后续开发的参考。

---

## 一、项目概览

### 1.1 硬件配置

| 模块 | 型号 / 接口 | 引脚 |
|---|---|---|
| MCU | STM32F411CEU6，100 MHz（HSI + PLL） | - |
| 屏幕 | ST7789，240×280，SPI1 + DMA2 | PB3=SCK、PB5=MOSI、PB7=RST、PB8=CS、PB9=DC、PB0=BLK |
| 触摸 | CST816S/T/D，软件 I2C（独立总线） | PA15=RST、PB4=SDA、PB6=SCL |
| 六轴 | MPU6050，软件 I2C（传感器共享总线） | PB13=SDA、PB14=SCL、PB12=INT |
| 温湿度 | AHT21，同传感器共享总线 | PB13=SDA、PB14=SCL |
| 调试 | USART1，115200 8N1 | PA9=TX、PA10=RX |
| 电源/按键 | - | PA3=PWR_EN、PA4=WAKE、PA5=KEY1、PA8=BLE_EN、PB15=LED_EN |

屏幕固定参数：RGB565、LVGL 16 位色深、可见区 Y 偏移 20、SPI 初始 12.5 MHz。

### 1.2 软件架构

```text
Core/          CubeMX 生成，只改 USER CODE 区域
BSP/           板级驱动：delay、lcd、soft_i2c、sensor_i2c、touch、mpu6050、aht21、wdog
Task/          FreeRTOS 任务：task_init、task_input、task_display、task_sensor、config.h
UI/            SquareLine 1.6.3 生成页面 + ui_navigation
UserLib/       LVGL 8.3.11、FreeRTOS、eMPL（DMP）
```

- 显示任务独占 LVGL，所有 `lv_*` 只在 `TaskDisplay` 中调用。
- 输入任务统一采样 CST816 等输入源，通过单槽队列把状态和手势交给显示任务。
- MPU6050 和 AHT21 共用一条软件 I2C 总线 `sensor_i2c`，用两层互斥锁保护。

### 1.3 当前构建状态

```text
0 Error(s), 22 Warning(s)
Code=143432 RO-data=219572 RW-data=988 ZI-data=83476
```

当前工程完整编译通过；22 条警告全部来自 SquareLine `ui_helpers.c` 和 LVGL 上游源码，本次修改的 BSP、Task 与 eMPL 接入文件无警告。

---

## 二、开发进度

### 2.1 显示与 LVGL

- ST7789 驱动在 `BSP/Src/lcd.c`，坐标统一在驱动内加 20 像素 Y 偏移。
- LVGL 8.3.11，16 位色深，`LV_COLOR_16_SWAP=0`。
- `lv_port_disp.c` 支持 16/32 位色深，当前使用 16 位路径。
- SquareLine 导出的页面在 `UI/`；16 张图片已转 `LV_IMG_CF_INDEXED_8BIT`，`face.png` 和 `setting.png` 保留 `LV_IMG_CF_TRUE_COLOR_ALPHA`。
- 重新导出时保持 LVGL 8.3.11 + 16 位色深，并确认 `ui.h` 的 `LV_IMG_DECLARE()` 与图片文件一致。

### 2.2 UI 导航

- 导航集中在 `UI/ui_navigation.c/.h`，页面点击和手势都走导航接口。
- 当前 10 个页面：Home、Setting、Environment、Heartrate、Timer、Calendar、Bluetooth、Compass、Config、Info。
- 页面懒加载：首次进入时创建，之后保留在 LVGL 内存池。
- 导航规则：
  - Home 上滑 / 右滑 -> Setting；
  - 非 Home 右滑 -> 返回上一页；
  - Setting 列表点击 -> 对应功能页；
  - Setting 中的“设置” -> Config，“详细信息” -> Info。
- Home 的三个图片按钮（温度/湿度/心率）必须走 `UiNavigation_GoTo()`，不能直接调用 `_ui_screen_change()`。

### 2.3 任务划分

| 任务 | 优先级 | 栈 | 周期 | 职责 |
|---|---:|---:|---:|---|
| TaskInit | 4 | 512 words | 启动一次 | 板级硬件初始化、创建其他任务、删除自身 |
| TaskDisplay | 2 | 2048 words | 5~30 ms | LVGL、页面导航 |
| TaskInput | 1 | 512 words | 10 ms | CST816 等输入源采样、手势门控、发布状态 |
| TaskSensor | 1 | 256 words | 按读取节奏 | AHT21/MPU6050 数据读取 |
| Idle | 0 | 128 words | 事件驱动 | 静态分配 |

- 输入 -> 显示：单槽触摸状态队列 + 单槽手势队列；后续按键事件可继续在输入任务内扩展。
- LVGL 非线程安全，其他任务只能通过队列或任务通知向显示任务发送事件，不能直接调用 `lv_*`。

### 2.4 软件 I2C 与互斥锁

**两条独立总线：**

| 总线 | 实例 | 引脚 | 使用设备 |
|---|---|---|---|
| 触摸总线 | `s_touch_i2c` | PB4 / PB6 | CST816 |
| 传感器总线 | `s_sensor_i2c`（通过 `SensorI2C_Get()` 访问） | PB13 / PB14 | MPU6050、AHT21 |

**两层锁模型（传感器总线）：**

```text
设备事务锁（s_mpu_mutex / s_aht21_mutex）
        ↓ 先获取
总线锁（s_sensor_i2c.mutex）
        ↓ 后获取
```

- `s_sensor_i2c.mutex`：soft_i2c 在单次 I2C 事务内获取，AHT21 和 MPU6050 共用。
- `s_mpu_mutex`：保护 MPU 初始化全程和 `dmp_read_fifo`。
- `s_aht21_mutex`：保护 AHT21 的完整测量流程（触发 -> 等待 -> 轮询 -> 读数据）。
- 锁顺序固定为“设备锁 -> 总线锁”，禁止反向获取，避免死锁。
- 公共总线实例位于 `BSP/Src/sensor_i2c.c`，不再定义在通用 `soft_i2c.c` 中；`TaskInit` 调用一次 `SensorI2C_Init()`。
- AHT21/MPU6050 的设备锁在各自初始化时内部创建，不再向公共头文件暴露锁管理接口。
- 触摸总线独立使用 `s_touch_mutex -> s_touch_i2c.mutex`，不会与传感器总线互相阻塞。
- `soft_i2c` 在总线锁不存在或获取失败时直接返回错误，禁止无锁事务。
- soft_i2c 还提供总线恢复（9 个时钟脉冲释放 SDA）和 SCL 时钟拉伸超时。

### 2.5 MPU6050 与 DMP

- 文件：`BSP/Src/mpu6050.c/.h` + `UserLib/eMPL/`（`inv_mpu`、`inv_mpu_dmp_motion_driver`）。
- 初始化流程：WHO_AM_I -> `mpu_init` -> 传感器/FIFO/采样率 -> 加载 DMP 固件 -> 方向矩阵 -> 使能特性 -> 使能 DMP -> 自检 -> 42 Hz LPF。
- 采样 100 Hz，陀螺 ±2000 dps，加速度 ±4 g。
- 对外接口：
  - `MPU_DMP_Init()`：初始化；
  - `MPU_DMP_GetData(raw, attitude)`：读原始六轴 + 欧拉角（roll / pitch / yaw）。
- 陀螺角速度做了一阶低通滤波（`ALPHA = 0.5`）。
- DMP 已启用 `DMP_FEATURE_TAP`、`DMP_FEATURE_ANDROID_ORIENT`，但当前只输出欧拉角，未单独解析 tap/orient 事件。

### 2.6 AHT21

- 文件：`BSP/Src/aht21.c/.h`。
- 接口：`AHT_Init()`、`AHT_ReadData()`、`AHT_SoftReset()`。
- 测量流程：触发测量 -> 等待 80 ms -> 轮询 BUSY -> 读 7 字节 -> CRC8 校验 -> 换算温湿度。
- 全程由 `aht21_mutex` 保护，避免多任务并发打乱测量状态或数据。

### 2.7 调试输出

- `BSP/Src/debug.c/.h` 提供 `DBG_PRINTF`。
- 默认 `DEBUG_UART_ENABLE = 0`，printf 无输出；设为 1 后 `fputc` 重定向到 USART1。
- 业务代码统一使用 `DBG_PRINTF`，不要直接调用 `printf`。

---
## 三、问题排查记录

### 3.1 右滑返回时连续返回多次

**现象**

在功能页右滑返回上一页时，一次物理滑动有时会连续返回多层。

**根因**

CST816 在滑动过程中会持续上报 `GestureID`（例如 `RIGHTGLIDE = 0x04`）。触摸任务每 10 ms 采样一次，未做门控时会把同一个滑动手势重复写入手势事件队列，显示任务随后重复消费并多次调用 `UiNavigation_Back()`。

**修改**

在 `BSP/Src/touch.c` 中新增 `Touch_FilterGesture()` 门控状态机：

- 一次接触（按下到松手）只发布一次滑动手势；
- 发布滑动手势后把 `s_gesture_armed` 置为 `false`；
- 只有当检测到松手（`finger_count == 0`）并且 `GestureID` 回到 `NOGESTURE` 后，才重新允许下一次滑动。

### 3.2 右滑返回时容易触发点击

**现象**

右滑返回的松手动作有时会被 LVGL 判定为点击，触发按钮或图标的 `LV_EVENT_CLICKED`。

**根因**

LVGL 指针输入设备在按压状态下，松手会进入 `indev_proc_release()` 并发送 `LV_EVENT_CLICKED`。右滑返回时如果按压状态没有及时取消，松手就被 LVGL 当作点击处理。

**修改**

在 `UserLib/Lvgl/porting/lv_port_indev.c` 新增 `lv_port_indev_cancel_press()`，内部调用 `lv_indev_wait_release()`。显示任务在消费到“会切换页面”的手势时先调用该函数取消当前按压；下一次读到松手时只发送 `LV_EVENT_PRESS_LOST`，不再生成 `LV_EVENT_CLICKED`。

### 3.3 Setting 页上下滑动不顺畅、会触发点击

**现象**

在 Setting 页上下滑动列表时，要么页面无法滚动，要么滚动过程触发按钮点击。

**根因**

- 显示任务此前对任何滑动手势（包括 `UPGLIDE`、`DOWNGLIDE`）都调用 `lv_port_indev_cancel_press()`。
- LVGL 8.3 中，输入设备一旦处于 `wait_until_release` 状态，`indev_proc_press()` 会直接返回，不再执行滚动处理，导致 Setting 页纵向滚动被打断，按压/释放状态也异常。
- `LV_INDEV_DEF_READ_PERIOD` 为 30 ms，相对 10 ms 触摸采样偏慢，影响滚动跟手性。

**修改**

1. 在 `UI/ui_navigation.c` 新增 `UiNavigation_GestureChangesPage()`，只判断手势是否真的会触发页面切换；
2. `Task/Src/task_display.c` 只在 `UiNavigation_GestureChangesPage() == true` 时调用 `lv_port_indev_cancel_press()`；
3. `UserLib/Lvgl/lv_conf.h` 将 `LV_INDEV_DEF_READ_PERIOD` 从 30 ms 调整为 10 ms。

Setting 页的 `UPGLIDE` / `DOWNGLIDE` 保留给 LVGL 原生滚动，不再取消按压。

### 3.4 Home 图片按钮绕过导航状态机

**现象**

- 从 Home 页点击温度、湿度、心率图片按钮进入对应页面后，右滑无法返回 Home；
- 在这些页面内上滑会弹出 Setting；
- 只有从 Home 图片按钮进入时才会出现，从 Setting 列表进入则正常。

**根因**

`ui_Home.c` 中三个图片按钮的事件回调仍使用 SquareLine 生成的 `_ui_screen_change()` 直接切换屏幕，绕过了 `ui_navigation.c` 的导航状态机：

- `s_current_page` 没有更新，仍为 `UI_PAGE_HOME`；
- 历史栈没有压入 Home。

因此右滑返回时被判定为“Home 页右滑空操作”，上滑时被判定为“Home 页上滑进入 Setting”。

**修改**

把三个图片按钮回调改为统一走导航接口，并引入 `ui_navigation.h`：

```c
#include "../ui_navigation.h"

// 温度按钮
UiNavigation_GoTo(UI_PAGE_ENVIRONMENT);
// 湿度按钮
UiNavigation_GoTo(UI_PAGE_ENVIRONMENT);
// 心率按钮
UiNavigation_GoTo(UI_PAGE_HEARTRATE);
```

### 3.5 AHT21 事务锁未生效

**现象**

`aht21_mutex` 虽然创建了，但没有任何地方使用；`AHT_Init()` 也不创建锁。多任务并发调用时，AHT21 的测量状态和数据可能被打乱。

**根因**

- `AHT21_LOCK/UNLOCK` 宏只有定义、没有调用；
- `AHT_Init()` 没有调用 `AHT_CreateMutex()`；
- `AHT_CreateMutex` / `AHT_MutexDelete` 未在头文件声明；
- `AHT_MutexDelete` / `MPU_MutexDelete` 对 NULL 没有判空。

**修改**

- `AHT_Init`、`AHT_ReadData`、`AHT_SoftReset` 用 `AHT_LOCK/UNLOCK` 保护完整流程，用 `goto exit` 统一释放；
- `AHT_Init` 调用 `AHT_CreateMutex()` 并检查锁是否创建成功；
- `aht21.h` 补充 `AHT_CreateMutex` / `AHT_MutexDelete` 声明；
- 两个 `MutexDelete` 都先判空再删除；
- `mpu6050.c` 把 `id` / `cfg` 移到函数开头，消除 `goto` 跳过初始化的 11 个警告。

### 3.6 printf 未重定向

**现象**

MPU 初始化里的 `printf` 在无调试器时可能卡死或进入 HardFault。

**根因**

工程没有提供 `fputc` 重定向，标准 C 库的 `printf` 会走 semihosting。

**修改**

统一到 `BSP/Src/debug.c`：

- `DBG_PRINTF` 默认关闭（`DEBUG_UART_ENABLE = 0`）；
- 启用后 `fputc` 重定向到 USART1；
- 业务代码统一使用 `DBG_PRINTF`。

### 3.7 下载后整机黑屏、背光不亮

**现象**

烧录本工程固件后，屏幕完全黑屏、背光不亮；同一块硬件烧录原工程 `Software/OV_Watch` 固件显示和操作正常。

**根因**

`BSP/Src/delay.c` 的 `delay_us()` 依赖 DWT 周期计数器：

```c
while ((DWT->CYCCNT - start_cycles) < delay_cycles) { /* 忙等 */ }
```

但 `DWT_Init()` 在整个工程里没有任何调用点，链接器已经把它当作未使用代码删除（`Project3_OVWatch.map` 中有 `Removing delay.o(i.DWT_Init), (40 bytes)`）。复位后 `DWT_CTRL.CYCCNTENA = 0`，`DWT->CYCCNT` 恒为 0，`CYCCNT - start_cycles` 永远小于 `delay_cycles`，因此 `delay_us()` 不会返回。

固件启动后调度器先运行优先级更高的 `TaskTouch`（当时的优先级：触摸 2、显示 1）：

```text
vTaskStartScheduler()
  -> TaskTouch
       -> Touch_Init()
            -> Soft_I2C_Init()
                 -> delay_us(SOFT_I2C_DELAY)   // 永久挂死
```

`TaskDisplay`（优先级 1）被永久抢占，`Lcd_Init()`、`HAL_TIM_PWM_Start()`、`Lcd_SetBacklightPercent()`、`lv_init()` 全部没有执行，于是表现为“整机黑屏、背光也不亮”。

反汇编确认（修复前 `delay_us`）：

```text
0x08006c6a: LDR  r4, = 0xE0001000     ; DWT 基址
0x08006c6e: LDR  r5, [r4, #4]         ; start = CYCCNT
0x08006c7c: LDR  r1, [r4, #4]         ; 循环读 CYCCNT（无上限）
0x08006c7e: SUBS r1, r1, r5
0x08006c80: CMP  r1, r0
0x08006c82: BCC  0x08006c7c
```

**修改**

1. `BSP/Src/delay.c`：
   - `DWT_Init()` 显式置位 `DEMCR.TRCENA`、清零 `CYCCNT`、置位 `DWT_CTRL.CYCCNTENA`；
   - `delay_us()` 发现计数器未使能时自动调用 `DWT_Init()`；
   - DWT 仍不可用时退化为有上限的忙等，并给周期等待加 `guard` 上限，保证任何情况下都不会死等。
2. `Core/Src/main.c`：`HAL_Init()` 之后调用 `DWT_Init()`，把使能动作放在调度器启动之前。

**为什么之前能跑、问题却是"突然"出现的**

DWT 和 CoreDebug 属于 Cortex-M4 的**内核调试寄存器**，普通系统复位不会把它们清零（只有上电复位或调试复位才恢复复位值）。所以在这之前，调试器/某次运行很可能已经把 `CYCCNTENA` 打开过，`delay_us()` 恰好能工作，缺陷一直潜伏；一旦整机彻底断电（拔电池、长时间断电）或改用不设置该位的运行方式，`CYCCNT` 重新恒为 0，`delay_us()` 立刻变成死循环，黑屏就"突然"出现了。

这类"改配置就复发/自愈、时好时坏"的现象，优先怀疑依赖隐式状态（内核调试寄存器、未初始化外设）的代码；忙等延时必须有上限，不能只依赖外部状态。

**验证要点**

- Rebuild 后下载，**断电再上电**复测（不要只看调试器复位后的表现）；
- 上电应在 0.3 s 内出现首页，且不依赖调试器；
- 不要用 PC13 做启动指示：V2.4 原理图上 PC13（U1 第 2 脚）是**悬空**的，闪了也看不见。

### 3.8 硬件复核（原理图）与启动时序加固

> 本节改动是**硬件加固 + 启动时序优化**，不是 3.7 黑屏的根因——本工程此前从未配置过外部看门狗也能正常运行。记录下来，避免后续做低功耗/量产时再踩。

**依据**

工作区原理图 `SCH_Core_2024-05-26.pdf`（OV-Watch V2.4 Core 板）逐引脚核对结果：

| MCU 引脚 | 端口 | 网络 | 固件配置 |
|---:|---|---|---|
| 2 | PC13 | **NC（悬空）** | 曾当作调试灯，实际看不到 |
| 13 | PA3 | POWER_EN | 输出高，锁住 TPS63020 供电 ✅ |
| 18 | PB0 | LCD_BLK | TIM3_CH3 PWM ✅ |
| 19 | PB1 | #WDOG_EN | 现已配置为输出高（旁路看门狗） |
| 20 | PB2 | WDI | 现已配置为输出低 |
| 39 / 41 / 46 / 45 / 43 | PB3 / PB5 / PB9 / PB8 / PB7 | LCD_CLK / MOSI / DC / CS / RST | ✅ |
| 40 / 42 / 38 | PB4 / PB6 / PA15 | TP_SDA / TP_SCL / TP_RST | ✅ |

![LCD 连接器与背光开关](schematic/core_lcd_connector.png)

外部看门狗电路（U8 TPS3823-33DBVR + U9 BL1551B）：

![核心板原理图](schematic/core_board_full.png)

![看门狗与 LCD 电路](schematic/core_lcd_and_wdog.png)

- U9 把 MCU 的 NRST 在 `A1 = 3V3/10K 上拉` 与 `A2 = TPS3823 RESET#` 之间切换，选择端 ENB = PB1(#WDOG_EN)；
- 原工程语义：`WDOG_Enable()` = PB1 低（TPS3823 接管 NRST），`WDOG_Disnable()` = PB1 高（旁路）；
- TPS3823 超时 `t_tout = 0.9/1.6/2.5 s`，`td = 120/200/300 ms`；原工程用 `WDOGFeedTask` 每 100 ms 翻转 PB2 喂狗；
- TPS3823 的 `MR#` 有内部 52 kΩ 上拉，原理图悬空是安全的；`WDI` 悬空按手册会禁用看门狗。

**本次保留下来的改动**

1. `Core/Src/gpio.c` 新增 `Board_WdogPinsInit()`：上电后尽早把 PB1 拉高（旁路看门狗）、PB2 拉低，让 NRST 路由确定。喂狗翻转已经去掉——看门狗被旁路时不需要喂。
2. `Core/Src/main.c`：`HAL_Init()` → `DWT_Init()` → `Board_WdogPinsInit()`；删除 PC13 调试灯和全部 `HAL_Delay` 启动闪灯。
3. `Task/Inc/config.h`：`TASK_DISPLAY_PRIORITY = 2`、`TASK_TOUCH_PRIORITY = 1`，显示任务先创建、优先级更高。
4. `Task/Src/task_display.c`：上电稳定时间固定为 `TASK_DISPLAY_POWER_SETTLE_MS = 100 ms`。

**黑屏真正恢复的原因**

1. **3.7 的 DWT 初始化**——根因修复，`delay_us()` 不再死循环；
2. **删除启动路径上约 4 s 的不可见延时**（3 s PC13 闪灯 + 显示任务里 1 s 延时），显示初始化从"复位后约 5 s"提前到"约 0.3 s"；
3. **显示任务先创建且优先级高于触摸任务**，`Lcd_Init()`/LVGL 初始化不再排在触摸采样之后。

**状态**：以上改动后整机显示、背光、LVGL、触摸均已回归正常。

### 3.9 复盘要点

1. 诊断用的引脚必须先在原理图上确认连了什么——PC13 悬空，导致前一轮"闪灯定位"完全没有信息量。
2. 内核调试寄存器不随系统复位清零，依赖它们的代码会"时好时坏"，问题可能在断电后才暴露。
3. 显示初始化要尽早、且不能被其他任务抢占；不要把秒级延时放在显示初始化之前。
4. 任何忙等延时都要有上限（`guard`），不能无条件依赖外部状态。
5. 验证"下载后黑屏"必须做**冷启动**（断电重上电）测试，调试器复位会掩盖问题。

---

## 四、回归验证清单

> 2026-11-26：修复 3.7 后整机显示、背光、LVGL、触摸已恢复正常。以下条目保留作为逐项回归清单。

### 4.1 显示与触摸

1. 点击首页温度 / 湿度 / 心率图标能进入对应页面；
2. 首页右滑或上滑能进入 Setting；
3. 功能页右滑只返回一层，不连续返回；
4. 右滑返回松手时不触发按钮点击；
5. Home 图片按钮进入的页面右滑能返回 Home，且上滑不再弹 Setting；
6. Setting 列表可以正常上下滚动，不触发页面跳转；
7. 从按钮上开始上下滑动，不触发点击；
8. Setting 列表所有入口都能进入对应页面；
9. 连续切换页面后不花屏、不死机；
10. 触摸任务和显示任务同时运行时没有明显卡顿。

### 4.2 传感器

1. MPU6050 `WHO_AM_I = 0x68`，DMP 初始化成功；
2. 欧拉角随手腕转动合理变化，方向与实物一致；
3. AHT21 温湿度读数合理，CRC 校验通过；
4. MPU6050 与 AHT21 反复交替读取不丢数据、不死锁；
5. 连续运行 2 小时无 HardFault、无 I2C 卡死。

---

## 五、后续计划

1. **TaskSensor**：周期读取 AHT21，把温湿度快照交给显示任务。
2. **TaskMotion**：周期读取 MPU6050，判断抬腕 / 静止 / 运动状态，驱动屏幕亮灭。
3. **手腕运动状态**：用 pitch 角 + 加速度判断抬腕，用陀螺角速度模长判断运动/静止。
4. **RTC 时间显示**：主页时间与日期。
5. **电池与电源状态**：电压采集、电量估算、低电量提示。
6. **蓝牙 / 心率算法**：后期按需接入。

> 运动功能接入时，建议新增独立任务，不要直接在 `TaskDisplay` 中读传感器；数据通过队列或快照传给显示任务，保持 LVGL 单线程访问。
