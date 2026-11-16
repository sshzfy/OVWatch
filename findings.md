# Findings: OV-Watch V2.4 参考工程与原理图调研

## 工程与工具链
- 参考工程：`D:\Data\OV-Watch-main\Software\OV_Watch`
- 参考原理图：
  - `D:\Data\OV-Watch-main\Hardware\SCH_Core_2024-05-26.pdf`
  - `D:\Data\OV-Watch-main\Hardware\SCH_Back_2024-05-26.pdf`
- MCU：STM32F411CEU6，UFQFPN48
- 原工程工具链：Keil MDK-ARM
- 当前工作区工具链：STM32CubeIDE/GCC（虽然路径包含 `Keil`）
- 原工程版本与原理图均对应 OV-Watch V2.4，许可证 GPL-3.0

## 时钟与存储
- 板上没有外部 HSE，PH0/PH1 为 NC
- HSI 16 MHz -> PLL M=8/N=100/P=2 -> 100 MHz
- AHB 100 MHz，APB1 50 MHz，APB2 100 MHz
- LSE 32.768 kHz（X1）提供 RTC，接 PC14/PC15
- MCU SRAM 128 KB，Flash 512 KB

## LCD 与触摸
- 控制器：ST7789
- 可见区域：240 x 280，竖屏
- 控制器显存高度 320，`OFFSET_Y = 20`
- SPI1：PB3=SCK，PB5=MOSI
- SPI 模式：CPOL=High，CPHA=2Edge（Mode 3），MSB First
- 原工程 SPI 约 50 Mbit/s
- DMA：DMA2_Stream2，Channel 2，SPI1_TX
- 控制脚：PB7=RES，PB8=CS，PB9=DC
- 背光：PB0=TIM3_CH3，Prescaler=99，Period=300
- 原 `.ioc` 未完整声明控制脚，控制脚在 `LCD_GPIO_Init()` 中手工初始化
- 18 pin LCD FPC 同时包含触摸信号和背光 LED 回路
- 触摸 CST816：
  - `TP_SDA = PB4`
  - `TP_SCL = PB6`
  - `TP_RST = PA15`
  - `TP_INT` 只出现在 FPC，未连接到 MCU
  - 因此固件必须轮询触摸，不可配置触摸 EXTI

## 电源、按键与看门狗
- `POWER_EN = PA3`，控制 TPS63020 EN；MCU 启动后必须尽早拉高以锁住电源
- `WAKE = PA4`，来自电源键网络；参考代码中把它称为 KEY2
- `KEY1 = PA5`，板载 SW1 按下接地
- 电池检测：`BAT_DET = PA1/ADC1_IN1`
- 充电检测：`CHARGE = PA2`
- 外部看门狗：`#WDOG_EN = PB1`（低有效使能），`WDI = PB2`
- `LED_EN = PB15`，控制 Back 板 LED
- `BLE_EN = PA8`，控制 BLE 模块 3.3 V 电源开关

## 存储与蓝牙
- EEPROM BL24C02：`PROM_SDA = PA11`，`PROM_SCL = PA12`
- BLE KT6328：`USART1_TX = PA9`，`USART1_RX = PA10`
- SWD：`SWDIO = PA13`，`SWCLK = PA14`

## 传感器板
- Core H5 与 Back H2 为 9 pin 对接
- 公共软 I2C：`SENSOR_SDA = PB13`，`SENSOR_SCL = PB14`
- MPU6050 INT：`SENSOR_INT = PB12`
- 共享总线的器件：AHT21、SPL06-001、MPU6050、LSM303DLHC、EM7028
- LSM303 的部分中断和 EM7028 INT 是否回连 MCU，需要按实物网络继续确认
- 心率/运动算法属于后续范围，不在基础显示版本内

## LVGL
- 版本：8.2.x
- RGB565，`LV_COLOR_DEPTH=16`
- `LV_COLOR_16_SWAP=1`
- 原配置 `LV_MEM_SIZE=48 KB`
- 双缓冲，每块约为 `240*280/10=6720` 像素（约 13.4 KB）
- `lv_port_disp.c` 通过 SPI DMA 刷屏，DMA 完成后调用 `lv_disp_flush_ready()`
- FreeRTOS tick hook 中调用 `lv_tick_inc(1)`
- Display task 周期调用 `lv_task_handler()`

## UI
- 页面栈管理：主页、菜单、子页面
- 原主页包含时间、日期、电池、步数、温湿度、心率等控件
- 大量中文字体和图标以 C 数组存在，Flash 占用较大

## 实施结论
1. 不应直接把原工程全量复制到当前空工程；先建立最小显示链路。
2. CubeMX 应显式配置原工程手工初始化的 LCD 控制脚。
3. 当前 `.ioc` 已有 100 MHz PLL 和 LSE/RTC 骨架，可在此基础上增量修改。
4. 配置时必须使用 HSI，不能启用 HSE。
5. PA3 电源保持脚必须优先初始化，否则松手可能掉电。
6. 第一版应避免 FreeRTOS、触摸和传感器同时参与，先验证 LCD 和 DMA。
7. 详细引脚表见 `docs/bringup/pinmap.md`。
