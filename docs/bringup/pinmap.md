# OV-Watch V2.4 引脚核对表

来源：`SCH_Core_2024-05-26.pdf`、`SCH_Back_2024-05-26.pdf`，并交叉核对参考工程代码。
状态：原理图核对完成；尚待实物万用表/示波器复核。

## 1. MCU 与时钟

| 项目 | 结论 |
|---|---|
| MCU | STM32F411CEU6，UFQFPN48 |
| 主时钟 | HSI 16 MHz + PLL，100 MHz |
| 外部高速晶振 | 未安装；PH0/PH1 为 NC，禁止配置 HSE |
| RTC 晶振 | X1 32.768 kHz，接 PC14/PC15 |
| 调试接口 | SWDIO=PA13，SWCLK=PA14，NRST 引出 |
| BOOT0 | 板上拉/下拉见 BOOT0 网络，按原板保留 |

## 2. 显示与触摸

| 信号 | MCU 引脚 | 方向/复用 | 说明 |
|---|---|---|---|
| LCD_CLK | PB3 | SPI1_SCK，AF5 | ST7789 SPI 模式 3 |
| LCD_MOSI | PB5 | SPI1_MOSI，AF5 | 只写，无 MISO |
| LCD_RST | PB7 | GPIO 输出 | 高有效释放复位 |
| LCD_CS | PB8 | GPIO 输出 | 低有效 |
| LCD_DC | PB9 | GPIO 输出 | 0=命令，1=数据 |
| LCD_BLK | PB0 | TIM3_CH3 PWM | 高电平经 MOSFET 打开背光 |
| TP_RST | PA15 | GPIO 输出 | CST816 复位，高电平释放 |
| TP_SDA | PB4 | GPIO 开漏/软 I2C | 4.7 kΩ 上拉 |
| TP_SCL | PB6 | GPIO 开漏/软 I2C | 4.7 kΩ 上拉 |
| TP_INT | 未接 MCU | - | 原理图只在 FPC 上出现，固件必须轮询触摸 |

### LCD FPC X2（18 pin）

| Pin | 网络 | 说明 |
|---:|---|---|
| 1 | GND | 地 |
| 2 | 3V3 | 逻辑供电 |
| 3 | TP_INT | 未接 MCU，悬空/测试点 |
| 4 | TP_RST | 接 PA15 |
| 5 | TP_SDA | 接 PB4 |
| 6 | TP_SCL | 接 PB6 |
| 7 | GND | 地 |
| 8 | LCD_RST | 接 PB7 |
| 9 | LCD_MOSI | 接 PB5 |
| 10 | LCD_CLK | 接 PB3 |
| 11 | LCD_CS | 接 PB8 |
| 12 | LCD_DC | 接 PB9 |
| 13 | GND | 与 14 共地 |
| 14 | GND | 与 13 共地 |
| 15 | 3V3 | 与 16 共 3V3 |
| 16 | 3V3 | 与 15 共 3V3 |
| 17 | LEDK | 经 MOSFET 由 LCD_BLK 控制 |
| 18 | GND | 地 |

## 3. 按键、电源和电池

| 信号 | MCU 引脚 | 方向 | 说明 |
|---|---|---|---|
| KEY1 | PA5 | 输入，内部上拉 | 板载 SW1 按下接地，低有效 |
| WAKE | PA4 | 输入 | 来自电源键/WAKE 网络；代码中常称 KEY2 |
| POWER_EN | PA3 | 输出 | 拉高维持 TPS63020 供电，启动后必须尽早设置 |
| CHARGE | PA2 | 输入 | TP4056 充电状态 |
| BAT_DET | PA1 | ADC1_IN1 | 电池分压检测 |

**关键上电顺序：** 按下电源键后 TPS63020 先被硬件拉起，MCU 启动后必须尽快把 PA3 置高，否则松开电源键可能断电。CubeMX 中应把 PA3 配置为推挽输出且初始电平 High。

## 4. 传感器板互连

Core 板 H5 与 Back 板 H2 为 9 pin 对接：

| Core H5 | 信号 | Back H2 | 说明 |
|---:|---|---:|---|
| 1 | GND | 1 | 地 |
| 2 | SENSOR_INT | 2 | MPU6050 INT |
| 3 | SENSOR_SDA | 3 | 公共软 I2C SDA |
| 4 | SENSOR_SCL | 4 | 公共软 I2C SCL |
| 5 | LED_EN | 5 | 传感器板 LED 使能 |
| 6 | BLE_EN | 6 | 蓝牙模块电源使能 |
| 7 | USART1_TX | 7 | 接 BLE_RX |
| 8 | USART1_RX | 8 | 接 BLE_TX |
| 9 | 3V3 | 9 | 3.3 V |

传感器公共总线：

| 器件 | SDA/SCL | 中断/其他 |
|---|---|---|
| MPU6050 | PB13/PB14 | INT→PB12 |
| SPL06-001 | PB13/PB14 | - |
| AHT21 | PB13/PB14 | - |
| LSM303DLHC | PB13/PB14 | INT 未全部引回 MCU |
| EM7028 | PB13/PB14 | INT 网络存在，需按实物确认是否引回 |

## 5. 存储、蓝牙、LED、看门狗

| 信号 | MCU 引脚 | 方向 | 说明 |
|---|---|---|---|
| PROM_SDA | PA11 | GPIO 开漏/软 I2C | BL24C02 EEPROM |
| PROM_SCL | PA12 | GPIO 开漏/软 I2C | BL24C02 EEPROM |
| USART1_TX | PA9 | AF7 | 接 BLE RX |
| USART1_RX | PA10 | AF7 | 接 BLE TX |
| BLE_EN | PA8 | 输出 | BL1551B 控制 BLE 3V3 |
| LED_EN | PB15 | 输出 | 传感器板 LED 使能 |
| #WDOG_EN | PB1 | 输出 | 低有效打开外部 TPS3823 看门狗 |
| WDI | PB2 | 输出 | 看门狗喂狗翻转脚 |

## 6. 与旧计划的修正项

1. `PB1` 不是触摸中断，而是外部看门狗使能 `#WDOG_EN`。
2. 触摸没有 MCU 中断脚，必须通过软 I2C 轮询手指数量和坐标。
3. `PA4` 是电源键/WAKE 网络，不应描述成独立的第二个用户按键。
4. `PA3` 必须作为电源保持脚优先初始化，不能等到 UI 或 RTOS 启动后才处理。
5. 板上没有 HSE，系统时钟必须从 HSI 起 PLL。
6. EEPROM 总线是 PA11/PA12，不要误配到 PB11/PB12。
7. 传感器公共总线是 PB13/PB14，PB12 只接 MPU6050 INT。
