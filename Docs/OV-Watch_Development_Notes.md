# OV-Watch 复刻项目开发笔记

> 本文件由 `Docs/` 下三个文档整合而成：
> - 基础显示开发计划
> - SquareLine 页面接入说明
> - UI 导航与任务划分
>
> 并新增“手势滑动问题排查记录”章节，汇总 UI 导航开发过程中遇到的触摸手势问题、根因与修复方式。

---
# Part 1: 基础显示开发计划


> **执行原则：** 每次只推进一个可独立验证的模块。当前模块没有通过编译、烧录和现象验收前，不接入下一层。先做“裸机屏幕链路”，再做 LVGL 和最小 UI，最后才考虑输入、RTC、RTOS 与传感器扩展。

**Goal:** 在 STM32F411CEU6 + OV-Watch V2.4 硬件上完成基础固件，使 ST7789 屏幕、背光、SPI/DMA、LVGL 和最小手表主页稳定工作，并建立后续接入 RTC、按键、触摸和传感器的清晰接口。

**Architecture:** 采用分层结构：`Core` 只保留 CubeMX 生成代码，`BSP` 封装板级硬件，`Middlewares` 放置 LVGL，`User` 放置应用和页面逻辑。第一阶段使用裸机主循环和 `HAL_GetTick()`，不在显示尚未稳定时引入 FreeRTOS。

**Tech Stack:** STM32CubeMX、Keil MDK-ARM V5.32、STM32F4 HAL、ST7789、LVGL 8.2.x、C99/Cortex-M4。

**Reference:**
- 原工程：`D:\Data\OV-Watch-main\Software\OV_Watch`
- 原理图：`D:\Data\OV-Watch-main\Hardware\SCH_Core_2024-05-26.pdf`、`SCH_Back_2024-05-26.pdf`
- 当前工程：`D:\Code\Keil\Project3_OVWatch`

## 0. 当前工程状态与边界

### 0.1 已具备的基础

当前 `.ioc` 已配置以下主要内容：

- MCU：STM32F411CEU6，UFQFPN48。
- 时钟：HSI 16 MHz，PLL M=8/N=100/P=2，SYSCLK 100 MHz。
- RTC：LSE 32.768 kHz，异步分频 127，同步分频 255。
- SPI1：主机、8 bit、CPOL High、CPHA 2Edge、软件 NSS、12.5 MHz。
- SPI1_TX：DMA2 Stream2，Channel 2，Normal 模式，NVIC 已开启。
- TIM3_CH3：PB0 背光 PWM，Prescaler=99、Period=300。
- USART1：PA9/PA10，115200 8N1，用于调试和后续 BLE。
- 屏幕/触摸 GPIO：PB3、PB5、PB7、PB8、PB9、PB0、PA15、PB4、PB6。
- 电源/输入 GPIO：PA3=PWR_EN、PA5=KEY1、PA4=WAKE、PA8=BLE_EN、PB15=LEN_EN。
- 当前工程已成功编译：0 error，0 warning。

模块文件约束：每个 BSP 模块只保留一对同名 `.c/.h` 文件。LCD 的尺寸、坐标偏移、RGB565 打包和可见区裁剪逻辑已合并到 `BSP/Src/lcd.c` 与 `BSP/Inc/lcd.h`，不再保留独立的 `lcd_geometry.c/.h`。坐标辅助函数使用头文件内联实现，既避免重复源文件，也保留主机侧单元测试能力。

### 0.2 本阶段范围

本阶段要实现：

1. 安全上电、SWD 下载、UART 调试日志。
2. ST7789 裸机初始化和纯色/坐标自检。
3. 背光 PWM 调节。
4. SPI + DMA 异步刷屏。
5. LVGL 8.2 移植和最小主页。
6. RTC 时间/日期显示。
7. KEY1 和 CST816 触摸的基础输入。
8. 最小菜单与页面切换。
9. 连续运行和内存占用验证。

### 0.3 明确延期

以下内容不进入第一版验收：

- 心率测量算法、PPG 滤波、血氧算法。
- 运动检测、计步、抬腕识别、姿态融合。
- MPU6050、LSM303、SPL06、AHT21、EM7028 的完整驱动。
- 蓝牙通信、IAP/OTA、Bootloader。
- 电池充电管理、电量算法、低功耗 STOP/STANDBY。
- 外部 TPS3823 看门狗的正式启用。
- 大型中文字库、游戏、计算器、指南针等页面。

## 1. 硬件与引脚基线

### 1.1 屏幕和触摸

| 信号 | MCU 引脚 | 配置 | 说明 |
|---|---|---|---|
| LCD_SCK | PB3 | SPI1_SCK，AF5 | SPI 模式 3 |
| LCD_MOSI | PB5 | SPI1_MOSI，AF5 | 只有写方向 |
| LCD_RST | PB7 | GPIO 输出，默认高 | 低电平复位 |
| LCD_CS | PB8 | GPIO 输出，默认高 | 低有效 |
| LCD_DC | PB9 | GPIO 输出 | 0=命令，1=数据 |
| LCD_BLK | PB0 | TIM3_CH3 PWM | 高电平打开背光 |
| TP_RST | PA15 | GPIO 输出，默认高 | CST816 复位 |
| TP_SDA | PB4 | GPIO 开漏/软 I2C | 外部 4.7 kOhm 上拉 |
| TP_SCL | PB6 | GPIO 开漏/软 I2C | 外部 4.7 kOhm 上拉 |
| TP_INT | 未接 MCU | - | 只能轮询 CST816，不能配置 EXTI |

固定参数：

- 屏幕控制器：ST7789。
- 可见区域：240 x 280，竖屏。
- 控制器显存：240 x 320。
- 可见区域 Y 偏移：20。
- 像素格式：RGB565。
- LVGL 颜色深度：16 bit。
- LVGL 字节交换：`LV_COLOR_16_SWAP=1`，与 8 bit SPI 发送方式匹配。
- CST816 I2C 地址：0x15；芯片 ID 寄存器 0xA7。

### 1.2 时钟和调试

- 板上没有 25 MHz HSE，系统时钟只能使用 HSI + PLL。
- RTC 使用 LSE 32.768 kHz。
- SWD：PA13=SWDIO，PA14=SWCLK。
- 调试串口：PA9=TX，PA10=RX。
- USART1 同时连接后续 BLE 模块。调试时保持 `BLE_EN=0`，避免蓝牙模块占用串口；如果背板已连接，先确认 BLE 模块不会干扰 TX/RX。

### 1.3 无电池条件下的上电建议

当前 PCB 未接电池，必须把电源测试单独作为一个里程碑：

1. 首选使用限流稳压电源，从电池焊盘或 BAT 连接器输入 3.7-4.0 V，限流先设 100-150 mA，USB 不连接。
2. 如果板上没有可安全接入的 BAT 焊盘，可先用 USB 给板子供电，但 TP4056 不是带负载共享的 power-path 充电器，无电池带载时可能出现异常；需要观察输入电流、3V3 电压和器件温升。
3. 不建议直接把外部 3.3 V 强行灌入 `3V3` 网络，除非确认不会反灌 TPS63020 输出。
4. 不允许 USB 和外部电源同时接入。
5. 第一次上电把背光调到 10% 或更低；确认 3V3 稳定、无异常发热后再提高亮度。
6. 无电池阶段不验收充电状态、电量百分比、TPS63020 效率、RTC 断电保持。

### 1.4 本阶段必须保持关闭的外设

| 外设 | 处理 |
|---|---|
| BLE 模块 | `PA8=BLE_EN=0`，不初始化、不发送 AT 指令 |
| 传感器板 LED | `PB15=LEN_EN=0` |
| 外部看门狗 | `PB1=#WDOG_EN` 保持高，`PB2=WDI` 不翻转；本阶段不接看门狗逻辑 |
| 传感器公共 I2C | 不配置、不访问，避免和触摸调试互相干扰 |
| 电池检测/充电中断 | 不进入 UI 主流程，电池图标显示占位值 |

## 2. CubeMX 配置目标

### 2.1 RCC 和时钟

| 项目 | 配置 |
|---|---|
| HSI | On，16 MHz |
| HSE | Disabled；不要等待不存在的 HSE |
| LSE | On，32.768 kHz |
| PLL Source | HSI |
| PLL M / N / P / Q | 8 / 100 / 2 / 4 |
| SYSCLK | 100 MHz |
| AHB | 100 MHz |
| APB1 | 50 MHz |
| APB2 | 100 MHz |
| Flash Latency | 3 WS |
| Voltage Scale | Scale 1 |

验证方法：在 `SystemClock_Config()` 后通过 UART 打印 `HAL_RCC_GetHCLKFreq()`、`HAL_RCC_GetPCLK1Freq()`、`HAL_RCC_GetPCLK2Freq()`，应为 100/50/100 MHz。

### 2.2 SYS 和调试

- Debug：Serial Wire。
- Timebase：TIM1。保留当前配置，便于后续迁移到 FreeRTOS。
- 不使用 SysTick 作为后续 RTOS 的 HAL 时基。
- 当前阶段不启用 FreeRTOS。

### 2.3 SPI1

| 项目 | 初始值 | 稳定后可选 |
|---|---|---|
| Mode | Master | Master |
| Direction | 2 Lines 或 TX Only | TX Only |
| Data Size | 8 bit | 8 bit |
| CPOL | High | High |
| CPHA | 2Edge | 2Edge |
| NSS | Software | Software |
| First Bit | MSB | MSB |
| Prescaler | 8，12.5 MHz | 4，25 MHz；最后再试 2，50 MHz |
| CRC | Disabled | Disabled |

初始必须使用 12.5 MHz，不要一开始就使用 50 MHz。只有纯色、坐标和 DMA 测试稳定后才逐级提速。

### 2.4 SPI1_TX DMA

- DMA2 Stream2，Channel 2。
- Direction：Memory to Peripheral。
- MemInc：Enable。
- PeriphInc：Disable。
- Peripheral/Memory data alignment：Byte。
- Mode：Normal。
- Priority：Low。
- NVIC：`DMA2_Stream2_IRQn` 使能，优先级 5。
- LVGL 缓冲区必须至少 4 字节对齐。

### 2.5 TIM3 背光 PWM

| 项目 | 配置 |
|---|---|
| Channel | TIM3_CH3，PB0 |
| Prescaler | 99 |
| Period/ARR | 300 |
| PWM Mode | PWM1 |
| Polarity | High |
| Pulse | 0，初始化时背光关闭 |

计算：TIM3 时钟 100 MHz / (99+1) / (300+1) ≈ 3.32 kHz。该频率高于常见可见闪烁范围。

亮度 API 建议使用 `0..300` 的原始比较值或 `0..100%` 映射，不使用原工程的 `dc*PWM_PERIOD/100` 作为唯一入口，方便统一处理 0% 和 100%。

### 2.6 RTC

- Clock Source：LSE。
- Hour Format：24 小时。
- Asynchronous Prescaler：127。
- Synchronous Prescaler：255。
- Output：Disabled。
- 第一版不依赖 RTC WakeUp 中断；如果暂时不需要，保持唤醒定时器关闭，避免把时间显示和低功耗逻辑混在一起。
- 无电池时断电后时间会丢失，因此本阶段只验证“持续供电时更新时间”，不验证断电走时。

### 2.7 USART1

| 项目 | 配置 |
|---|---|
| Baud Rate | 115200 |
| Word Length | 8 bit |
| Parity | None |
| Stop Bits | 1 |
| Mode | TX/RX |
| TX/RX | PA9/PA10 |

要求实现：

- `printf()` 重定向到 USART1。
- 上电打印版本、复位原因、时钟、屏幕 ID/初始化状态、DMA 完成计数和错误计数。
- UART 中断/DMA 不阻塞显示主循环。第一版可以只用阻塞发送调试字符串。

### 2.8 GPIO 初始化顺序

CubeMX 生成顺序保持现状，但在应用初始化中明确：

1. 尽早把 `PWR_EN` 拉高。
2. 背光 PWM 比较值设为 0。
3. `LCD_CS=1`、`LCD_RST=1`、`TP_RST=1`。
4. `BLE_EN=0`、`LEN_EN=0`。
5. 初始化调试串口后打印启动信息。
6. 初始化屏幕，成功后再打开背光。

如果后续使用电池，`PWR_EN` 必须在 `HAL_Init()` 之前尽早拉高，避免用户松开电源键后系统掉电。该逻辑应放在 `main.c` 的 `USER CODE BEGIN 1` 内，并保证不破坏 CubeMX 再生成。

## 3. 推荐目录结构

```text
Core/                         CubeMX 生成代码，只改 USER CODE 区域
BSP/
  Board/
    board_power.c/.h          电源保持、板级早期初始化
    board_debug.c/.h          UART 日志和错误上报
  Display/
    st7789_port.c/.h          SPI、CS、DC、RST、延时
    st7789.c/.h               初始化、地址窗口、填充、刷屏、DMA 完成
  Input/
    cst816.c/.h               CST816 软 I2C 轮询
    key.c/.h                  KEY1 消抖
  Time/
    rtc_time.c/.h             RTC 时间读取和设置
Middlewares/
  LVGL/
    lvgl/                     LVGL 8.2 源码
    porting/
      lv_port_disp.c/.h       ST7789 显示适配
      lv_port_indev.c/.h      触摸输入适配
User/
  App/
    app_main.c/.h             初始化和主循环
    app_config.h              功能开关、测试模式
    ui_router.c/.h            页面切换
  UI/
    ui_home.c/.h              最小主页
    ui_menu.c/.h              最小菜单
    ui_test.c/.h              色块、网格、坐标测试页
  Assets/
    fonts/                    只放裁剪后的字体
docs/
  OV-Watch_basic_display_plan.md
  bringup/
    pinmap.md
    test-log.md
```

原则：

- `Core` 不直接调用业务和 LVGL。
- 页面不直接操作 SPI、GPIO 或 DMA。
- 屏幕驱动不依赖 LVGL。
- 业务数据通过结构体或简单服务接口传给页面。
- 不一次性复制原工程所有字体、图片和页面。

## 4. 模块开发顺序与验收

### M0：电源、工具链和可回退基线

**目标：** 确认硬件不会被错误供电，工程能够重复编译和烧录。

**工作：**

- 用万用表确认 BAT+/BAT-、3V3/GND 没有短路。
- 准备限流电源、ST-Link、逻辑分析仪或示波器。
- 确认 Keil 目标为 STM32F411CEU6、Flash 512 KB、RAM 128 KB。
- 记录当前 commit 或给工作区做一次备份提交。
- 建立 `docs/bringup/test-log.md`，记录板号、供电方式、固件版本和每次测试结果。

**验收：**

- 3V3 输出电压在 3.2-3.4 V。
- 空载/初始化电流没有异常跳变。
- ST-Link 能识别芯片并重复烧录。
- Clean + Rebuild 为 0 error、0 warning。

**不通过时：** 不接屏幕背光、不接传感器板，只检查电源和 SWD。

---

### M1：板级启动、时钟和调试日志

**目标：** 先证明 MCU、时钟、串口和基础 GPIO 是健康的。

**文件：**

- `BSP/Board/board_power.c/.h`
- `BSP/Board/board_debug.c/.h`
- `User/App/app_main.c/.h`
- 修改 `Core/Src/main.c` 的 USER CODE 区域

**实现要点：**

- `Board_PowerHold()`：把 PA3 拉高。
- `Board_DebugInit()`：初始化 UART1 日志。
- `Board_PrintClock()`：打印 HSI/PLL 后的时钟。
- 在 `main()` 初始化完成后进入 `App_Init()` 和 `App_Loop()`。
- 用 PB15 或 PC13 做一个 1 Hz 心跳，前提是确认不会影响其他功能。
- 暂时关闭背光和触摸，不上 LVGL。

**验收：**

- 串口 115200 连续输出启动日志。
- 日志包含时钟值 100/50/100 MHz。
- 心跳稳定，无随机复位。
- 反复断电/上电 10 次均能启动。

---

### M2：ST7789 低速裸机显示

**目标：** 不经过 LVGL，先用阻塞 SPI 点亮屏幕并显示可控图案。

**文件：**

- `BSP/Display/st7789_port.c/.h`
- `BSP/Display/st7789.c/.h`
- `User/UI/ui_test.c/.h`

**实现要点：**

- 初始化 SPI1 为 12.5 MHz、模式 3。
- 实现 `ST7789_WriteCommand()`、`ST7789_WriteData()`。
- 初始化序列参考原工程 `lcd_init.c`，但统一坐标接口。
- 所有坐标使用半开区间 `[x0, x1)`，避免原工程 `LCD_Fill` 和 `LCD_Color_Fill` 端点语义不一致。
- 统一 API：
  - `ST7789_Init()`
  - `ST7789_SetWindow(x, y, w, h)`
  - `ST7789_FillRect(x, y, w, h, rgb565)`
  - `ST7789_DrawTestPattern()`
- 初始化阶段 `LCD_CS=0`，结束后按事务释放 `LCD_CS=1`。
- 第一次只使用阻塞写，确认硬件链路后再替换为 DMA。

**验收图案：**

1. 全屏红、绿、蓝、黑、白。
2. 四个角各画 10 x 10 色块。
3. 画 1 像素边框，确认没有裁切。
4. 画横竖中心线，确认方向正确。
5. 画坐标网格，确认 Y 偏移为 20 且没有上下错位。
6. 连续上电 10 次，每次都能正常点亮。

**常见问题：**

- 全黑：检查背光、RST、CS、DC 和 SPI 模式。
- 红蓝互换：检查 RGB/BGR、MADCTL 和 RGB565 字节序。
- 上下偏移 20 像素：确认地址窗口 Y 加偏移。
- 图像错位：确认 X/Y 方向、窗口端点和半开区间换算。

---

### M3：背光 PWM 和亮度曲线

**目标：** 背光可调，且低亮度不闪、不啸叫、不过流。

**文件：**

- `BSP/Display/st7789.c/.h`
- `BSP/Board/board_power.c/.h`

**实现要点：**

- 启动时 PWM=0。
- 屏幕初始化成功后打开背光。
- `Board_SetBacklightPercent(uint8_t percent)` 限制到 0-100。
- 可加入简单 gamma 或最低亮度限幅，但第一版先保持线性映射，便于测量。
- 关闭背光时先把比较值设为 0，再停止 PWM。

**验收：**

- 0%、5%、10%、30%、60%、100% 亮度单调变化。
- 5% 不闪烁，无可见抖动。
- 100% 时电源电流和器件温度在安全范围。
- 示波器测得 PWM 约 3.3 kHz。
- 屏幕初始化完成前背光保持关闭。

---

### M4：SPI DMA 区域刷屏

**目标：** 用 DMA 完成异步刷屏，为 LVGL 提供稳定的 flush 接口。

**文件：**

- `BSP/Display/st7789.c/.h`
- `Core/Src/spi.c` 的生成配置
- `Core/Src/stm32f4xx_it.c` 的 DMA 中断入口

**实现要点：**

- 使用 `HAL_SPI_Transmit_DMA()`，长度单位为字节。
- DMA 源缓冲区使用 4 字节对齐的 `uint8_t` 或 `uint16_t` 数组。
- 一次 flush 的流程：
  1. 拉低 CS。
  2. 发命令 `0x2A/0x2B/0x2C` 设置窗口。
  3. 把 DC 置 1。
  4. 启动 DMA。
  5. DMA/SPI 完成后拉高 CS，并调用用户完成回调。
- 提供 `ST7789_FlushAsync()` 或 `ST7789_WritePixelsAsync()`。
- 错误回调必须清除 busy 状态，避免后续 flush 永久阻塞。
- 完成路径不要无限等待；对 `SPI_FLAG_BSY` 的等待设置上限或只在确认安全的最短路径内使用。

**测试缓冲区：**

- 准备一个 240 x 10 的 RGB565 测试缓冲区。
- 交替填充红/绿/蓝/白，连续刷新 100 次。
- 记录 DMA 完成次数、错误次数和单次刷新时间。

**验收：**

- 100 次刷新全部收到完成回调。
- 无死机、无花屏、无重复半屏。
- 12.5 MHz 下画面肉眼稳定。
- 再依次测试 25 MHz 和 50 MHz；只有前一级稳定才提高一级。
- 刷新期间 UART 心跳和主循环仍能运行。

---

### M5：LVGL 8.2 显示移植

**目标：** 让 LVGL 通过 ST7789 + DMA 正常显示对象，而不把 LVGL 直接绑死在 BSP 中。

**文件：**

- `Middlewares/LVGL/`
- `Middlewares/LVGL/porting/lv_port_disp.c/.h`
- `Middlewares/LVGL/porting/lv_port_indev.c/.h`
- `Middlewares/LVGL/lv_conf.h`
- `User/UI/ui_test.c/.h`

**关键配置：**

| 配置 | 第一版建议 |
|---|---|
| `LV_COLOR_DEPTH` | 16 |
| `LV_COLOR_16_SWAP` | 1 |
| `LV_MEM_CUSTOM` | 0 |
| `LV_MEM_SIZE` | 32 KB，先不要直接照搬原工程 48 KB |
| `LV_USE_LOG` | 1（调试期） |
| `LV_USE_ASSERT_NULL` | 1 |
| `LV_TICK_CUSTOM` | 0，使用 `lv_tick_inc(1)` |
| 显示缓冲 | 单缓冲起步，后续改双缓冲 |

**缓冲策略：**

- 不能使用整屏 framebuffer：`240 * 280 * 2 = 134400` 字节，大于 128 KB SRAM。
- 第一版使用 10 行单缓冲：`240 * 10 * 2 = 4800` 字节。
- 显示链路稳定后改为两个 10 行缓冲：约 9.6 KB。
- 任务栈、LVGL heap、DMA 缓冲和栈要留足余量，最终以 map 文件为准。

**实现要点：**

- `lv_port_disp_init()` 注册 240 x 280 显示。
- `disp_flush()` 只调用 BSP 的异步像素写入接口。
- DMA 完成回调调用 `lv_disp_flush_ready()`。
- `lv_tick_inc(1)` 在 1 ms 定时器或主循环中调用。
- 主循环调用 `lv_timer_handler()`，不要用 `HAL_Delay()` 阻塞整个 UI。
- 第一版不加载原工程全部中文字体，先用 LVGL 内置字体和数字，确认显示链路。

**验收：**

- 屏幕上显示静态标签 `OV-Watch DISPLAY OK`。
- 创建一个自动递增的数字和一个移动方块。
- 连续运行 30 分钟无 assert、无 HardFault、无花屏。
- 串口能报告 LVGL 内存使用和堆剩余。
- 颜色不互换，文字方向正确，Y 偏移正确。

---

### M6：最小手表主页

**目标：** 在不依赖传感器算法的情况下，做出可展示、可测试的最小 UI。

**文件：**

- `User/App/app_config.h`
- `User/App/ui_router.c/.h`
- `User/UI/ui_home.c/.h`
- `User/UI/ui_menu.c/.h`
- `User/UI/ui_test.c/.h`

**第一版页面：**

1. 启动页：显示固件版本和 `DISPLAY OK`。
2. 主页：
   - 大号时间占位 `--:--` 或 RTC 时间。
   - 日期占位。
   - 电池图标显示 `USB` 或 `--`，因为当前无电池。
   - 状态文字 `BLE OFF`、`SENSOR OFF`。
   - 一个进入菜单的按钮。
3. 菜单页：
   - `Display Test`
   - `Color Bars`
   - `About`
4. 显示测试页：
   - 纯色、边框、网格、触摸坐标十字线。

**界面约束：**

- 第一版优先使用内置 Montserrat 字体或少量 ASCII 字符。
- 如果需要中文，只生成实际用到的字符子集，例如“时间、日期、设置、显示、返回”，不要复制全部 `ui_font_Cuyuan*.c`。
- 页面切换先使用 LVGL screen load，不要在页面回调中执行长时间阻塞。
- 主页刷新频率控制在 1-10 Hz，不因刷新时间而整屏重绘。

**验收：**

- 上电自动进入主页。
- 主页、菜单、测试页可切换并可返回。
- 连续切换 100 次不崩溃。
- 显示测试页的色块、边框、网格和坐标均正确。

---

### M7：RTC 时间与日期

**目标：** 让主页显示真实 RTC 时间，为后续手表功能打基础。

**文件：**

- `BSP/Time/rtc_time.c/.h`
- `User/UI/ui_home.c/.h`

**实现要点：**

- 封装 `RTC_GetDateTime()` 和 `RTC_SetDateTime()`。
- 使用 `RTC_FORMAT_BIN`，避免 BCD 和十进制混用。
- 上电只在 RTC 备份寄存器未初始化或时间明显无效时设置默认时间。
- 当前无电池，断电后时间会重置，这是预期行为。
- 先通过调试串口或临时菜单设置时间，不把设置页面复杂度提前引入。
- 主页只在分钟或日期变化时更新对应标签。

**验收：**

- 连续供电 30 分钟，分钟变化正确。
- 复位但不掉电，时间不倒退。
- 断电重新上电，时间按“未初始化策略”重置。
- 日期和周几计算没有明显错误。

---

### M8：按键和触摸输入

**目标：** 建立最小输入链路，先保证不误触、不卡死。

**文件：**

- `BSP/Input/key.c/.h`
- `BSP/Input/cst816.c/.h`
- `Middlewares/LVGL/porting/lv_port_indev.c/.h`
- `User/App/ui_router.c/.h`

**按键：**

- KEY1=PA5，低有效，内部上拉。
- WAKE=PA4 是电源键/唤醒网络，不把它当作第二个独立用户按键。
- 先使用 10-20 ms 轮询消抖，不启用 EXTI。
- 按下和释放分别记录，避免长按重复触发。

**触摸：**

- 软 I2C：SDA=PB4，SCL=PB6。
- 复位：PA15。
- 轮询寄存器：手指数量、X/Y、手势 ID。
- `TP_INT` 未接 MCU，禁止依赖外部中断。
- I2C 总线要有超时和失败重试，不能在等待 ACK 时死循环。
- 触摸坐标增加边界限制，防止越界导致 LVGL 异常。

**验收：**

- 读 CST816 芯片 ID 稳定。
- 串口输出触点坐标，四角坐标与屏幕方向一致。
- 长按 KEY1 不重复触发。
- 触摸点击按钮和页面切换正常。
- 连续操作 10 分钟无 I2C 卡死、无 HardFault。

---

### M9：整合、长时间运行和内存验收

**目标：** 把显示、LVGL、RTC、输入和页面管理组合成可工作的基础固件。

**工作：**

- 固定 `app_config.h` 的测试开关，避免发布版本默认进入测试页。
- 上电进入主页，背光 10-30% 起步。
- 记录复位原因和版本号。
- 检查 Keil map 文件：
  - Flash 使用量。
  - SRAM 静态占用。
  - LVGL heap。
  - 显示缓冲。
  - 主栈和中断栈余量。
- 增加 `HAL_SPI_ErrorCallback()` 和 DMA 错误计数。
- 增加错误状态显示，例如 `LCD ERR`、`TOUCH ERR`。
- 连续运行至少 2 小时，反复切页和刷屏。
- 做 20 次冷启动测试和 20 次复位测试。

**验收：**

- 2 小时无 HardFault、无死循环、无花屏。
- 所有错误可以在串口日志中定位。
- Flash 和 SRAM 均有安全余量。
- 不依赖电池和传感器也可作为“基础显示版本”独立使用。

## 5. 推荐 API 和依赖关系

### 5.1 显示接口

```c
typedef enum {
    ST7789_OK = 0,
    ST7789_ERR_PARAM,
    ST7789_ERR_BUSY,
    ST7789_ERR_TIMEOUT,
    ST7789_ERR_DMA
} ST7789_Status_t;

ST7789_Status_t ST7789_Init(void);
ST7789_Status_t ST7789_FillRect(uint16_t x, uint16_t y,
                                uint16_t w, uint16_t h,
                                uint16_t rgb565);
ST7789_Status_t ST7789_WritePixelsAsync(uint16_t x, uint16_t y,
                                        uint16_t w, uint16_t h,
                                        const uint8_t *pixels,
                                        uint32_t byte_count);
bool ST7789_IsBusy(void);
void ST7789_SetFlushCompleteCallback(void (*callback)(void));
```

### 5.2 LVGL 适配接口

```c
void LVGL_Port_Init(void);
void LVGL_Port_TickInc(uint32_t ms);
uint32_t LVGL_Port_Handler(void);
```

### 5.3 应用接口

```c
void App_Init(void);
void App_Loop(void);
void App_RequestScreen(AppScreen_t screen);
```

### 5.4 依赖方向

```text
App/UI -> LVGL -> LVGL porting -> BSP Display -> HAL/SPI/DMA
App/UI -> BSP Time
App/UI -> BSP Input
BSP 不允许反向依赖 App/UI
```

## 6. 测试矩阵

| 编号 | 测试 | 方法 | 通过标准 |
|---|---|---|---|
| T01 | 电源 | 限流电源或 USB 上电 | 3V3 稳定，无异常发热，电流在预期范围 |
| T02 | SWD | 连接 ST-Link 烧录 | 可识别、可重复下载 |
| T03 | 编译 | Keil Clean + Rebuild | 0 error，0 warning |
| T04 | 时钟 | 串口打印时钟 | HCLK/PCLK1/PCLK2 = 100/50/100 MHz |
| T05 | UART | 连续输出心跳 | 无乱码，无丢帧 |
| T06 | SPI 波形 | 逻辑分析仪测 SCK/MOSI | 模式 3，频率符合配置 |
| T07 | LCD 初始化 | 上电 10 次 | 每次均能点亮 |
| T08 | 颜色 | 红/绿/蓝/黑/白 | 无红蓝互换、无断层 |
| T09 | 坐标 | 边框、四角色块、中心线 | 无偏移、无旋转错误 |
| T10 | 背光 | 0/5/10/30/60/100% | 单调、不闪、无啸叫 |
| T11 | DMA | 连续刷新 100 次 | 完成次数匹配，无卡死 |
| T12 | LVGL | 静态标签、动画、数字 | 无 assert，无花屏 |
| T13 | RTC | 持续供电 30 分钟 | 时间连续、分钟正确 |
| T14 | 按键 | 短按/长按/连续按 | 无重复触发，动作正确 |
| T15 | 触摸 | 四角和中心点击 | 坐标正确，无卡死 |
| T16 | 页面 | 连续切换 100 次 | 不崩溃、不泄漏 |
| T17 | 稳定性 | 连续运行 2 小时 | 无 HardFault、无看门狗误复位 |
| T18 | 内存 | 查看 map 和 LVGL heap | SRAM、Flash、栈均有余量 |
| T19 | 无电池行为 | 不上电池运行 | 不依赖充电和电量算法 |
| T20 | 看门狗隔离 | PB1 保持高，PB2 不翻转 | 不因外部看门狗首版配置导致复位 |

## 7. 风险、问题和排查顺序

### 7.1 屏幕不亮

按以下顺序检查：

1. 3V3 是否正常。
2. 背光 PWM 是否已启动，PB0 是否有波形。
3. LCD_RST 是否先低后高。
4. LCD_CS 是否在传输期间为低。
5. SPI SCK/MOSI 是否有波形。
6. CPOL/CPHA 是否为模式 3。
7. 初始化命令是否完整，是否等待了 120 ms 唤醒时间。

### 7.1.1 当前移植版的 bring-up 结论（2026-11-17）

已逐项对照原工程 `BSP/LCD/lcd_init.c`，以下配置一致，不是本次移植引入的问题：

- PB3/PB5 为 SPI1 SCK/MOSI，模式 3。
- PB7/PB8/PB9 为 LCD RST/CS/DC，PB0 为 TIM3_CH3 背光 PWM。
- ST7789 初始化命令、120 ms 唤醒等待、RGB565、Y 偏移 20 均与原工程一致。
- 原工程初始化序列同样发送 `0x21` 反显命令。

本次修正和增强：

1. 原工程的硬件初始化任务栈为 `128 * 10 = 1280` 字节，而当前工程最初只给了
   `configMINIMAL_STACK_SIZE = 128` 字（512 字节）。已把显示任务栈提高到
   512 字（2048 字节），避免 HAL_SPI 调用和测试图案导致栈溢出后停在黑屏。
2. 背光在面板初始化前就以 10% 打开；若后续 SPI 初始化失败，PC13 会闪烁，
   同时背光会以 20% 与 0% 交替变化，周期 120 ms，便于区分“没有电/背光坏”和“面板没收到数据”。
3. 测试图案启动时先依次整屏显示红、绿、蓝、白各 250 ms，再进入彩条/网格图案。
   只要任意一种颜色出现，就说明 MCU、背光、SPI 和基本写显存链路已经工作。

如果完整烧录后完全没有闪烁、也看不到四种整屏颜色，应先查硬件而不是继续改
ST7789 命令：

1. 测量 K2 的 3V3 引脚是否稳定。
2. 测量 PA3=`PWR_EN` 是否为高电平。
3. 用限流电源从 BAT 焊盘输入 3.7-4.0 V，USB 同时断开；无电池时不要默认
   TP4056 能稳定给系统供电。
4. 确认 SWD 能读到 STM32F411CEUx。仓库中的 `MDK-ARM/JLinkLog.txt` 曾记录
   “Can not attach to CPU”，这种情况下屏幕不亮与 LCD 驱动无关。

### 7.2 颜色错误

- 红蓝交换：检查 MADCTL 的 RGB/BGR 位。
- 颜色错位：检查 RGB565 高字节/低字节顺序。
- LVGL 颜色错误：确认 `LV_COLOR_16_SWAP=1` 和 DMA 以字节长度发送。
- 刷新一半：检查 DMA 长度、完成回调和 CS 释放时机。

### 7.3 画面上下偏移

- ST7789 控制器是 240 x 320。
- 可见区域是 240 x 280。
- 所有 Y 地址要加 20。
- 统一用 `x, y, w, h` 计算 `x1=x`、`x2=x+w-1`、`y1=y+20`、`y2=y+h-1+20`。

### 7.4 触摸不工作

- 检查 PB4/PB6 上拉和开漏配置。
- 检查 PA15 复位时序。
- 读 Chip ID 是否为 0xA7。
- 确认没有把 PB1 当成 TP_INT；PB1 是看门狗使能网络。
- 轮询失败时释放总线并重试，不要死等 ACK。

### 7.5 编译通过但运行死机

- 先关 LVGL，只保留 ST7789 裸机测试。
- 再关 DMA，改用阻塞 SPI。
- 再关 RTC 和触摸。
- 用二分法逐层恢复，不要同时修改电源、SPI、DMA 和 LVGL。

## 8. 需要补充的工程措施

1. **逻辑分析仪或示波器**：至少能抓 PB3、PB5、PB8、PB9 和 PB0；这是屏幕 bring-up 最有效的工具。
2. **串口日志**：每个模块打印初始化状态、错误码和版本号；不要只靠屏幕判断。
3. **测试模式**：保留颜色测试、网格测试、坐标测试和 LVGL demo 的编译开关，方便回归。
4. **引脚表**：把原理图、代码和实物测量结果写入 `docs/bringup/pinmap.md`，避免把 PB1、PB2、PB12 等网络混淆。
5. **测试记录**：每个模块记录日期、固件版本、供电方式、现象和结论，放入 `docs/bringup/test-log.md`。
6. **字体裁剪**：原工程字体总和很大，不能全部复制；先使用内置字体，再按实际中文文案生成子集。
7. **许可证**：原工程为 GPL-3.0。直接复制或修改其 BSP、UI、字体和图片后，对外发布需要遵守 GPL-3.0；LVGL 本身为 MIT。
8. **Bootloader 延期**：第一版直接烧录到 `0x08000000`，不要同时处理地址偏移、IAP 和 OTA。
9. **看门狗延期**：显示和输入稳定后再启用 TPS3823；启用前必须确认启动时间、喂狗任务和异常复位策略。
10. **低功耗延期**：等显示、RTC、输入稳定后再做 STOP 模式、背光关闭、触摸休眠和 RTC 唤醒。

## 9. 推荐里程碑

| 里程碑 | 内容 | 预计投入 | 通过标志 |
|---|---|---:|---|
| A | 电源、SWD、UART、时钟 | 0.5-1 天 | 能稳定启动并打印时钟 |
| B | ST7789 裸机点亮、颜色和坐标 | 1-2 天 | 纯色、边框、网格正确 |
| C | 背光、DMA、刷新性能 | 0.5-1 天 | 100 次 DMA 刷新无错误 |
| D | LVGL 移植和最小主页 | 1-2 天 | 标签、动画、主页稳定 |
| E | RTC、按键、触摸 | 1-2 天 | 时间更新和页面切换正常 |
| F | 整合和 2 小时稳定性 | 1 天 | 无 HardFault、无花屏 |

## 10. 实施顺序结论

严格按以下顺序推进：

```text
M0 电源/工具链
 -> M1 时钟/UART/心跳
 -> M2 ST7789 裸机点亮
 -> M3 背光 PWM
 -> M4 SPI DMA 刷屏
 -> M5 LVGL 显示移植
 -> M6 最小主页
 -> M7 RTC 时间
 -> M8 按键和触摸
 -> M9 整合与稳定性
 -> 后续：传感器、算法、BLE、Bootloader、低功耗、看门狗
```

第一个真正的里程碑不是“主页做出来”，而是：

> 在 12.5 MHz SPI、模式 3、Y 偏移 20 的条件下，屏幕能稳定显示正确的纯色、边框和网格，并且连续上电 10 次都能复现。

通过该里程碑后再引入 LVGL，可以最大程度避免把硬件问题、DMA 问题和 UI 框架问题混在一起。

## 11. 当前建议的下一步

1. 先完成 M0-M2，不要接入 LVGL 或传感器。
2. 用现有 `.ioc` 生成并确认 SPI/DMA/TIM/RTC 配置没有漂移。
3. 把原工程 `BSP/LCD/lcd_init.c` 作为 ST7789 初始化序列参考，但重新整理端口层和坐标接口。
4. 屏幕纯色、边框、网格全部通过后，再开始 M4 的 DMA 和 M5 的 LVGL。
5. 主页第一版只显示时间占位、日期占位、`USB/--` 电池占位和菜单入口；心率、运动、传感器和 BLE 均显示为未启用。
6. 每个里程碑通过后提交一次可回退版本，避免后续修改无法定位。

---

# Part 2: SquareLine 页面接入说明


## 当前状态

当前页面已由 SquareLine Studio 1.6.3 重新导出为：

```text
LVGL version: 8.3.11
LV_COLOR_DEPTH: 16
LV_COLOR_16_SWAP: 0
```

Keil 工程直接编译 `UI/images/` 下页面实际引用的 18 张 LVGL 8 图片，不再需要 `lvgl_ui_assets.c` 兼容文件。

其中 16 张不超过 256 种 RGBA 颜色的图片已转换为 `LV_IMG_CF_INDEXED_8BIT`，颜色和 Alpha 与转换前逐像素一致。`face.png`（323 色）和 `setting.png`（371 色）超过 256 色，仍保留 `LV_IMG_CF_TRUE_COLOR_ALPHA`。

## 图片规则

`UI/ui.h` 中共声明了 18 张图片，工程已逐一加入 Keil：

- temperature
- humidity
- heartrate
- heartbeat
- bluetooth
- stopwatch
- calendar
- environment
- health
- compass
- setting
- information
- flag
- start
- restart
- pause
- face
- pointer

以下两个文件仍是旧的 LVGL 9 描述符，但没有任何页面声明或引用它们，因此没有加入 Keil：

```text
UI/images/ui_img_humidity_main_png.c
UI/images/ui_img_temperature_main_png.c
```

不要在未转换的情况下把它们加入 Keil，否则会再次出现 `lv_image_dsc_t`、`LV_COLOR_FORMAT_I8` 等 LVGL 9 类型错误。

## LVGL 显示刷新

`UserLib/Lvgl/porting/lv_port_disp.c` 支持 16 位和 32 位色深：

- 16 位时直接把 LVGL RGB565 数据按高字节、低字节顺序发送给 LCD。
- 32 位时把 ARGB8888 转换为 RGB565 后发送。
- 当前工程使用 16 位路径。

## 触摸

`UserLib/Lvgl/porting/lv_port_indev.c` 把 CST816 注册为 LVGL 指针设备。触摸坐标使用 CST816 原始 X/Y，LCD 控制器的 20 像素行偏移只由 `lcd.c` 处理，不能重复扣减。

## 最近构建结果

当前已恢复多页面导航：`ui_init()` 只创建并加载 `ui_Home`，其他页面由 `UI/ui_navigation.c` 在首次进入时按需创建。CST816 由 `TaskTouch` 独立采样，显示任务消费触摸坐标快照和滑动手势，所有 LVGL 操作仍只在 `TaskDisplay` 中执行。

```text
0 Error(s), 22 Warning(s)
Code=131132 RO-data=216424 RW-data=868 ZI-data=83428
Total ROM Size=348432 bytes (340.27 KiB)
```

FreeRTOS 堆当前为 24 KB，触摸任务栈为 512 words，显示任务栈为 2048 words。上板仍需验证页面切换、手势方向和连续切换后的稳定性。

## SquareLine 后续重新导出

1. 保持目标为 LVGL 8.3.11、16 位色深。
2. 覆盖 `UI/` 后确认 `UI/ui.h` 中的 `LV_IMG_DECLARE()` 与图片文件一致。
3. 尽量在 SquareLine 导出时就选择 Indexed 8-bit；如果重新导出为 True Color Alpha，需要重新转换。
4. 默认字体已切换到 `ui_font_Cn16`，工程不再编译或链接 Montserrat 等内置字体。
5. Keil 中只编译实际被 `ui.h` 声明的图片。
6. 重新编译并检查链接结果。

实机显示颜色、触摸方向、手势方向和刷新性能仍需在硬件连接后验证。

---

# Part 3: UI 导航与任务划分


## 1. 当前实现

UI 导航已经集中到 `UI/ui_navigation.c/.h`，页面点击和 CST816 手势不再直接散落在 SquareLine 生成代码中。

当前页面：

```text
Home
Setting
Environment
Heartrate
Timer
Calendar
Bluetooth
Compass
Config
Info
```

页面采用按需创建：首次进入某个页面时调用对应的 `ui_xxx_screen_init()`，之后保留在 LVGL 内存池中。

## 2. 导航规则

### 点击

- 首页温度/湿度图标：进入 Environment。
- 首页心率图标：进入 Heartrate。
- 首页右滑或上滑：进入 Setting。
- Setting 列表：点击进入对应功能页。
- Setting 中的“设置”入口：进入 Config。
- Setting 中的“详细信息”入口：进入 Info。

### 滑动

- 首页右滑：进入 Setting。
- 首页上滑：进入 Setting。
- 非首页右滑：返回上一页。
- 下滑：暂不用于页面导航，保留给 Setting 等纵向滚动列表。
- 左滑：暂不使用，保留给后续快捷页面。

导航使用页面历史栈，因此：

```text
Home -> Setting -> Environment
Environment 右滑 -> Setting
```

如果直接从首页进入功能页：

```text
Home -> Environment
Environment 右滑 -> Home
```

## 3. 触摸任务

CST816 已独立为 `Task/Src/task_touch.c`。

触摸任务职责：

- 独占软件 I2C 和 CST816 访问；
- 初始化触摸控制器；
- 周期读取坐标、手指数量和手势；
- 向显示任务发布最新触摸状态；
- 将有效滑动手势放入单槽事件队列；
- 初始化失败时每秒重试。

触摸任务不负责：

- 不创建、删除或修改 LVGL 对象；
- 不执行页面切换；
- 不读取传感器；
- 不处理业务数据。

## 4. 显示与 UI 任务

`TaskDisplay` 仍是唯一的 LVGL 所有者。

职责：

- LCD 初始化与背光控制；
- 调用 `lv_timer_handler()`；
- 向 LVGL 提供触摸坐标快照；
- 消费滑动手势；
- 调用 `UiNavigation_HandleGesture()`；
- 后续消费系统数据和传感器数据并更新对应控件。

LVGL 不是线程安全的。后续即使增加独立应用任务，也只能通过队列或任务通知向显示任务发送“页面事件/数据更新事件”，不能直接调用 `lv_*`。

## 5. 当前任务配置

| 任务 | 优先级 | 栈大小 | 周期 | 说明 |
|---|---:|---:|---:|---|
| TaskTouch | 2 | 512 words | 10 ms 配置值，实际约 12 ms | CST816 采样与手势发布 |
| TaskDisplay | 1 | 2048 words | 5~30 ms | LCD、LVGL、页面导航 |
| Idle | 0 | 128 words | 事件驱动 | 静态分配 |

FreeRTOS 堆已从 10 KB 调整为 24 KB，为触摸任务、队列和后续基础任务预留空间。

## 6. 后续任务划分建议

### TaskSystem

建议优先级 2，栈 512~768 words，周期 500~1000 ms。

职责：

- RTC 时间读取；
- 电池电压和电量状态；
- 电源状态；
- 系统状态汇总。

数据通过结构体快照或队列交给显示任务。

### TaskSensor

建议优先级 2，栈 768~1024 words，周期 100~1000 ms。

职责：

- AHT21 温湿度；
- SPL06 气压；
- LSM303 加速度/磁力计；
- 其他低速传感器。

不同传感器可以共用任务，但建议各自保留独立驱动模块。

### TaskHealth

等心率和运动算法开发时再建立。

建议优先级 3，栈 1024 words 以上，采用事件或固定采样周期。

职责：

- EM7028 原始数据采集；
- 心率算法；
- 运动检测；
- 健康数据状态机。

初期 UI 只显示占位值，不需要建立该任务。

### TaskComm

接入蓝牙或串口协议后建立。

建议优先级 2，栈 1024 words 左右，事件驱动。

职责：

- KT6368A 或串口协议；
- 接收命令；
- 上传状态；
- 参数同步。

### TaskStorage

需要配置持久化或文件系统时建立。

建议优先级 1，事件驱动。

职责：

- EEPROM/Flash 参数；
- 日志；
- 配置版本管理。

## 7. 任务通信原则

- 触摸任务 -> 显示任务：单槽触摸状态队列 + 单槽滑动事件队列。
- 系统/传感器任务 -> 显示任务：数据快照或事件队列。
- 显示任务 -> 其他任务：命令队列或任务通知。
- 不在中断中直接更新 LVGL。
- 不在多个任务中同时访问同一个 I2C 总线。
- 后续如果多个传感器共用 I2C，应增加总线互斥或统一到单一传感器任务。

## 8. 当前验证重点

上板需要依次确认：

1. 点击首页温度、湿度、心率图标能进入对应页面；
2. 首页右滑或上滑能进入 Setting；
3. 功能页右滑能返回上一页；
4. Setting 列表可以正常上下滚动，不触发页面跳转；
5. Setting 列表所有入口都能进入对应页面；
6. 连续切换页面后不花屏、不死机；
7. 触摸任务和显示任务同时运行时没有明显卡顿。

---

# Part 4: 手势滑动问题排查记录

> 记录 UI 导航开发过程中遇到的触摸手势问题、根因与修复方式，便于后续回归排查。

## 4.1 右滑返回时连续返回多次

**现象**

在功能页右滑返回上一页时，一次物理滑动有时会连续返回多层。

**根因**

CST816 在滑动过程中会持续上报 `GestureID`（例如 `RIGHTGLIDE = 0x04`）。触摸任务每 10 ms 采样一次，未做门控时会把同一个滑动手势重复写入手势事件队列，显示任务随后重复消费并多次调用 `UiNavigation_Back()`。

**修复**

在 `BSP/Src/touch.c` 中新增 `Touch_FilterGesture()` 门控状态机：

- 一次接触（按下到松手）只发布一次滑动手势；
- 发布滑动手势后把 `s_gesture_armed` 置为 `false`；
- 只有当检测到松手（`finger_count == 0`）并且 `GestureID` 回到 `NOGESTURE` 后，才重新把 `s_gesture_armed` 置为 `true`，允许下一次滑动。

`Touch_GetGesture()` 现在返回的是已经门控后的手势。

## 4.2 右滑返回时容易触发点击手势

**现象**

右滑返回的松手动作有时会被 LVGL 判定为点击，触发按钮或图标的 `LV_EVENT_CLICKED`。

**根因**

LVGL 指针输入设备在按压状态下，松手会进入 `indev_proc_release()` 并发送 `LV_EVENT_CLICKED`。右滑返回时如果按压状态没有及时取消，松手就被 LVGL 当作点击处理。

**修复**

在 `UserLib/Lvgl/porting/lv_port_indev.c` 新增 `lv_port_indev_cancel_press()`，内部调用 `lv_indev_wait_release()`。显示任务在消费到“会切换页面”的手势时，先调用该函数取消当前按压；下一次读到松手时只发送 `LV_EVENT_PRESS_LOST`，不再生成 `LV_EVENT_CLICKED`。

## 4.3 Setting 页上下滑动不顺畅、会触发点击

**现象**

在 Setting 页上下滑动列表时，要么页面无法滚动，要么滚动过程触发按钮点击。

**根因**

- 显示任务此前对任何滑动手势（包括 `UPGLIDE`、`DOWNGLIDE`）都调用 `lv_port_indev_cancel_press()`。
- LVGL 8.3 中，输入设备一旦处于 `wait_until_release` 状态，`indev_proc_press()` 会直接返回，不再执行滚动处理，导致 Setting 页的纵向滚动被打断，按压/释放状态也异常，表现为误点击或滚动不顺畅。
- `LV_INDEV_DEF_READ_PERIOD` 为 30 ms，相对 10 ms 触摸采样偏慢，影响滚动跟手性。

**修复**

1. 在 `UI/ui_navigation.c` 新增 `UiNavigation_GestureChangesPage()`，只判断手势是否真的会触发页面切换：
   - 首页 `UPGLIDE` -> 进入 Setting，返回 `true`；
   - 非首页 `RIGHTGLIDE` -> 返回上一页，返回 `true`；
   - Setting 页中的 `UPGLIDE` / `DOWNGLIDE` 保留给 LVGL 原生滚动，返回 `false`。
2. `Task/Src/task_display.c` 只在 `UiNavigation_GestureChangesPage() == true` 时调用 `lv_port_indev_cancel_press()`，然后统一交给 `UiNavigation_HandleGesture()`。
3. `UserLib/Lvgl/lv_conf.h` 将 `LV_INDEV_DEF_READ_PERIOD` 从 30 ms 调整为 10 ms，匹配 `TASK_TOUCH_PERIOD_MS`，改善滚动跟手性。

## 4.4 回归验证要点

上板回归时依次确认：

1. 功能页右滑只返回一层，不连续返回；
2. 右滑返回松手时不触发按钮点击；
3. Home 页上滑能进入 Setting 页；
4. Setting 页上下滑动列表正常，不误触页面跳转；
5. 从按钮上开始上下滑动，不触发点击；
6. 正常点击按钮仍能进入对应页面。
