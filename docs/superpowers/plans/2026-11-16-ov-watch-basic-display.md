# OV-Watch 基础显示复刻实施计划

> **执行方式：** 按任务顺序逐项完成。每个任务先明确验收条件，再写代码、烧录验证并提交版本；未通过当前任务验收，不进入下一任务。

**Goal:** 在 STM32F411CEU6 上分阶段完成 ST7789 屏幕、背光、SPI/DMA、LVGL 和最小手表主页，使基础显示链路可以独立验证，并为后续 RTC、按键、触摸、传感器和 FreeRTOS 留出清晰接口。

**Architecture:** 先裸机点亮 LCD，再实现 DMA 刷屏，然后移植 LVGL，最后才接入 FreeRTOS。显示驱动分为“HAL/GPIO/SPI 端口层、ST7789 控制器层、LVGL 适配层”三层；UI、输入和业务数据通过独立接口解耦，避免一开始就把屏幕、RTOS 和传感器逻辑混在一起。

**Tech Stack:** STM32CubeMX、STM32CubeIDE/GCC（当前工程）或 Keil MDK-ARM、STM32F4 HAL、ST7789、LVGL 8.2、FreeRTOS/CMSIS-RTOS v2（最后引入）。

**Spec:** 用户需求与本文件“参考工程调研结论”章节。参考源码：`D:\Data\OV-Watch-main\Software\OV_Watch`。

## Global Constraints

- MCU 固定为 `STM32F411CEU6`，封装 `UFQFPN48`，Flash 512 KB，SRAM 128 KB。
- 显示面板按原工程的 `ST7789 240 x 280` 竖屏处理，控制器显存高度为 320，显示窗口需要 `Y offset = 20`。
- LVGL 版本优先使用 `8.2.x`，颜色格式为 RGB565；第一版固定 `LV_COLOR_DEPTH = 16`、`LV_COLOR_16_SWAP = 1`。
- 首版只实现显示、最小 UI、RTC 页面和基础输入；不实现心率算法、PPG 滤波、运动识别、计步、指南针、游戏、蓝牙 IAP。
- CubeMX 生成的 `Core/` 文件只修改 `USER CODE` 区域；自写代码放入 `BSP/`、`Middlewares/`、`User/`。
- 原工程为 GPL-3.0。直接复制或修改原工程代码后对外发布时，需要遵守 GPL-3.0；LVGL 本身为 MIT。
- 当前工作区 `D:\Code\Keil\Project3_OVWatch` 实际是 STM32CubeIDE/GCC 工程骨架，不是 Keil uVision 工程。先固定一个工具链，不能把 `.ioc` 同时生成的两套工程混在一起维护。

## 参考工程调研结论

| 项目 | 原工程事实 | 对本计划的影响 |
|---|---|---|
| MCU/时钟 | STM32F411CEU6，HSI 16 MHz，PLL M=8/N=100/P=2，SYSCLK 100 MHz；PH0/PH1 未接外部 HSE | 必须使用 HSI，禁止配置 HSE |
| RTC | LSE 32.768 kHz，PC14/PC15 | 保留；时间显示阶段再启用唤醒定时器 |
| LCD | ST7789，240 x 280，竖屏，Y offset 20 | 建立明确的 `LCD_W/LCD_H/LCD_OFFSET_Y` 宏 |
| LCD 总线 | SPI1，PB3=SCK，PB5=MOSI，模式 3，原工程约 50 Mbit/s | 先用低速 12.5 Mbit/s 点亮，再升到 50 Mbit/s |
| LCD 控制 | PB7=RES，PB8=CS，PB9=DC；原 `.ioc` 未完整列出，代码手工初始化 | 新工程应全部放进 CubeMX，避免隐藏配置 |
| 背光 | PB0=TIM3_CH3 PWM；原配置 Prescaler=99、Period=300 | 约 3.33 kHz，低亮度无闪烁 |
| DMA | SPI1_TX 使用 DMA2_Stream2，Channel 2，Normal 模式 | 刷屏关键配置，需开启 NVIC |
| LVGL | LVGL 8.2，双缓冲，RGB565，`LV_COLOR_16_SWAP=1`，`LV_MEM_SIZE=48 KB` | 首版可先用单缓冲/较小内存，稳定后再扩大 |
| UI | 页面栈 + 主页/菜单页 + 定时器刷新 | 先做最小主页，再逐步增加页面 |
| 输入 | KEY1=PA5 用户键；PA4=WAKE 电源键网络（代码中称 KEY2）；触摸 CST816 软 I2C，SDA=PB4，SCL=PB6，RST=PA15；TP_INT 未接 MCU | 显示稳定后再接输入；触摸只能轮询 |
| 电源 | PA3=POWER_EN 维持 TPS63020；PA1=ADC1_IN1 电池检测；PA2=CHARGE 充电检测 | PA3 必须在启动后尽早置高，否则松开电源键可能掉电 |
| 传感器 | AHT21/SPL06/MPU6050/LSM303/EM7028 共用 PB13/PB14 软 I2C；MPU INT=PB12 | 首版不接传感器，只保留 BSP 接口占位 |
| 看门狗 | 外部 TPS3823：PB1=#WDOG_EN（低有效），PB2=WDI | 首版保持看门狗关闭，基础显示稳定后再启用 |

## 模块依赖顺序

```text
M0 工程基线
  -> M1 CubeMX 时钟/引脚/外设
  -> M2 ST7789 端口层和初始化
  -> M3 纯色/图案/坐标测试
  -> M4 背光 PWM
  -> M5 SPI + DMA 区域刷新
  -> M6 LVGL 显示移植
  -> M7 最小主页
  -> M8 RTC 时间和日期
  -> M9 按键/触摸输入与页面切换
  -> M10 FreeRTOS 任务化
  -> M11 传感器与业务功能（后续）
```

---

## Task 0: 建立可回退的工程基线

**Files:**
- Create: `.gitignore`
- Create: `docs/bringup/pinmap.md`
- Create: `docs/bringup/test-log.md`

**Interfaces:**
- Consumes: 当前工程骨架。
- Produces: 可回退的 Git 基线、引脚事实表和硬件测试记录。

- [ ] **Step 1: 初始化版本控制并提交当前 CubeMX 骨架**

```powershell
git init
git add .
git commit -m "chore: import CubeMX skeleton"
```

- [ ] **Step 2: 写入 `.gitignore`**

```gitignore
Debug/
Release/
build/
*.o
*.d
*.elf
*.bin
*.hex
*.map
*.list
.settings/
.metadata/
```

- [ ] **Step 3: 对照 `SCH_Core_2024-05-26.pdf`、`SCH_Back_2024-05-26.pdf` 和参考代码，确认每个 LCD、按键、触摸、电源引脚**

`docs/bringup/pinmap.md` 至少记录：信号名、MCU 引脚、复用功能、方向、默认电平、是否与其他模块冲突、验证结果。

- [ ] **Step 4: 验收**

编译当前空工程并下载；SWD 可连接、无 HardFault、可再次烧录。验收后提交。

---

## Task 1: CubeMX 生成“显示优先”的基础工程

**Files:**
- Modify: `Project3_OVWatch.ioc`
- Generated: `Core/Src/spi.c`, `Core/Src/tim.c`, `Core/Src/gpio.c`, `Core/Src/dma.c`, `Core/Src/main.c`
- Create: `docs/bringup/cubemx-config.md`

**Interfaces:**
- Consumes: Task 0 的引脚事实表。
- Produces: `hspi1`、`htim3`、LCD 控制 GPIO、DMA2 Stream2 中断，以及后续驱动可直接调用的 HAL 句柄。

### CubeMX 配置清单

| 配置项 | 设置 |
|---|---|
| RCC | HSI ON；PLL Source=HSI，M=8，N=100，P=2；SYSCLK=100 MHz；AHB=100 MHz；APB1=50 MHz；APB2=100 MHz |
| LSE/RTC | LSE=ON；RTC Clock=LSE；先只启用日历，不启用 FreeRTOS |
| SYS | Debug=Serial Wire；无 RTOS 阶段 Timebase=SysTick |
| SPI1 | Mode=Transmit Only Master；Data Size=8 bit；CPOL=High；CPHA=2 Edge；NSS=Software；MSB First；Prescaler 先设为 8（12.5 Mbit/s） |
| SPI1 引脚 | PB3=SPI1_SCK，PB5=SPI1_MOSI |
| DMA | SPI1_TX -> DMA2 Stream2/Channel 2；Memory→Peripheral；Byte/Byte；MemInc=Enable；Normal；Low；FIFO Disable |
| DMA NVIC | 启用 `DMA2_Stream2_IRQn`，优先级先设 5 |
| TIM3 | PWM Generation CH3；Prescaler=99；Period=300；Pulse=0 |
| TIM3 引脚 | PB0=TIM3_CH3 |
| LCD GPIO | PB7=LCD_RST，PB8=LCD_CS，PB9=LCD_DC，全部 Output Push-Pull，初值 High |
| 触摸 GPIO（可先配） | PA15=TOUCH_RST Output High；PB4/PB6=GPIO Open-Drain + Pull-up；TP_INT 未接 MCU，不配置 EXTI |
| 按键/电源 GPIO | PA5=KEY1 Input Pull-up；PA4=WAKE Input；PA3=POWER_EN Output High 初值；PA8=BLE_EN Output Low；PB15=LED_EN Output Low |
| 看门狗 GPIO | PB1=#WDOG_EN Output High（关闭）；PB2=WDI Output Low |
| 可选调试串口 | USART1 PA9/PA10，先 115200，8N1；若直接连接 BLE 模块则另建配置分支 |
| 可选 ADC | PA1=ADC1_IN1，采样时间先 480 cycles |
| 存储 GPIO（可先配） | PA11=PROM_SDA，PA12=PROM_SCL，GPIO Open-Drain + Pull-up |

- [ ] **Step 1: 在 CubeMX 中逐项完成上述配置并生成代码**

只选择当前使用的工具链。当前工程建议继续用 `STM32CubeIDE`；如果最终确定用 Keil，则在 Project Manager 中改为 `MDK-ARM` 后重新生成，不维护两套。

- [ ] **Step 2: 检查生成结果**

确认 `MX_SPI1_Init()`、`MX_TIM3_Init()`、`MX_DMA_Init()` 被 `main()` 调用；确认 PB3/PB5、PB0、PB7/PB8/PB9 复用没有冲突；确认 PA3 在 `MX_GPIO_Init()` 中配置为推挽输出且初始电平为 High。

- [ ] **Step 3: 编译和烧录**

Expected: 0 error；程序运行后不进入 `Error_Handler()`。

- [ ] **Step 4: 用逻辑分析仪或示波器验证**

上电后 CS/DC/RST 为高；启动 PWM 后 PB0 有约 3.33 kHz 方波；SPI 发送测试字节时 PB3 有 12.5 MHz 时钟、PB5 有数据。

- [ ] **Step 5: 验收并提交**

提交信息示例：`feat: configure spi lcd dma and backlight`.

---

## Task 2: 实现 ST7789 端口层和初始化

**Files:**
- Create: `BSP/LCD/lcd_port.h`
- Create: `BSP/LCD/lcd_port.c`
- Create: `BSP/LCD/st7789.h`
- Create: `BSP/LCD/st7789.c`
- Modify: `Core/Src/main.c` 的 `USER CODE` 区域

**Interfaces:**
- Consumes: `hspi1`、`htim3`、LCD GPIO。
- Produces:

```c
void LCD_Port_Init(void);
void LCD_Select(bool selected);
void LCD_CommandMode(bool data);
void LCD_Reset(void);
HAL_StatusTypeDef LCD_WriteCommand(uint8_t command);
HAL_StatusTypeDef LCD_WriteData(const uint8_t *data, size_t length);
HAL_StatusTypeDef LCD_WriteDataDMA(const uint8_t *data, size_t length);
void LCD_SetAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void LCD_Backlight_Init(void);
void LCD_Backlight_Set(uint8_t percent);
```

- [ ] **Step 1: 先写编译期约束**

```c
_Static_assert(LCD_WIDTH == 240, "OV-Watch V2.4 ST7789 width mismatch");
_Static_assert(LCD_HEIGHT == 280, "OV-Watch V2.4 ST7789 height mismatch");
_Static_assert(LCD_OFFSET_Y == 20, "ST7789 visible-area Y offset mismatch");
```

- [ ] **Step 2: 实现端口层**

CS、DC、RST 只通过 `LCD_*` 函数操作；SPI 总线只在端口层调用。地址窗口坐标使用闭区间，并在驱动内部加 `LCD_OFFSET_Y`。

- [ ] **Step 3: 实现 ST7789 初始化序列**

从参考工程 `lcd_init.c` 移植 `0x11`、`0x36`、`0x3A=0x05`、`0xB2`、`0xB7`、`0xBB`、`0xC0`、`0xC2`、`0xC3`、`0xC4`、`0xC6`、`0xD0`、`0xE0`、`0xE1`、`0x21`、`0x29`。初始化后延时至少 120 ms。

- [ ] **Step 4: 在 `main()` 中按此顺序启动**

```c
LCD_Port_Init();
LCD_Backlight_Init();
ST7789_Init();
LCD_Backlight_Set(30);
```

- [ ] **Step 5: 验收**

屏幕背光点亮；初始化后全屏不再保持随机花屏；重复上电 10 次均能进入已知状态。若全屏黑，先检查 RES/CS/DC 和 SPI 模式，不要直接接 LVGL。

---

## Task 3: 完成纯色、图案和坐标自检

**Files:**
- Create: `BSP/LCD/lcd_selftest.h`
- Create: `BSP/LCD/lcd_selftest.c`
- Modify: `Core/Src/main.c` 的 `USER CODE` 区域

**Interfaces:**
- Consumes: `LCD_SetAddressWindow()`、`LCD_WriteData()`。
- Produces: `void LCD_SelfTest_Run(void);`，后续每次改 SPI/DMA/初始化序列都可复用。

- [ ] **Step 1: 先定义验收图样**

```c
void LCD_SelfTest_Run(void)
{
    ST7789_FillScreen(0xF800); /* red */
    HAL_Delay(500);
    ST7789_FillScreen(0x07E0); /* green */
    HAL_Delay(500);
    ST7789_FillScreen(0x001F); /* blue */
    HAL_Delay(500);
    ST7789_FillScreen(0x0000); /* black */
    ST7789_DrawRect(0, 0, 239, 279, 0xFFFF);
    ST7789_DrawRect(10, 10, 229, 269, 0xFFFF);
}
```

- [ ] **Step 2: 用横向缓冲区实现填充，禁止逐像素发送**

```c
static uint16_t line_buf[LCD_WIDTH];
```

每次填满一行后，用 `LCD_WriteData()` 或 DMA 发送 480 字节；这样可显著降低 HAL 调用开销。

- [ ] **Step 3: 验证颜色和方向**

Expected: 红、绿、蓝顺序正确；边框四边完整；没有 20 像素上下偏移；没有一行错位或颜色字节颠倒。

- [ ] **Step 4: 记录异常对照**

| 现象 | 优先检查 |
|---|---|
| 红蓝互换 | `LV_COLOR_16_SWAP` 或数据字节序 |
| 图像上下错 20 像素 | `LCD_OFFSET_Y` |
| 只有半边显示 | 地址窗口结束坐标或 DMA 长度 |
| 随机噪点 | SPI 速率、地线、CS/DC 时序、供电 |
| 全黑但背光亮 | RST/DC/初始化序列/SPI 模式 |

- [ ] **Step 5: 验收并提交**

通过后提交：`feat: add st7789 bring-up self test`.

---

## Task 4: 验证背光 PWM 和低亮度稳定性

**Files:**
- Modify: `BSP/LCD/lcd_port.c`
- Modify: `docs/bringup/test-log.md`

**Interfaces:**
- Consumes: `htim3`。
- Produces: `LCD_Backlight_Set(0..100)`，其中 0 为关闭，100 为最大亮度。

- [ ] **Step 1: 启动 PWM 通道**

`HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3);`

- [ ] **Step 2: 映射亮度**

```c
uint32_t compare = (__HAL_TIM_GET_AUTORELOAD(&htim3) + 1U) * percent / 100U;
__HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, compare);
```

- [ ] **Step 3: 测试 0%、5%、30%、60%、100%**

Expected: 亮度单调变化；低亮度无明显闪烁；无异常啸叫；屏幕供电电流在安全范围内。

- [ ] **Step 4: 验收并提交**

提交：`feat: add lcd backlight control`.

---

## Task 5: 打通 SPI + DMA 区域刷新

**Files:**
- Modify: `BSP/LCD/lcd_port.c`
- Modify: `BSP/LCD/lcd_port.h`
- Modify: `BSP/LCD/st7789.c`
- Create: `BSP/LCD/lcd_dma.h`
- Create: `BSP/LCD/lcd_dma.c`

**Interfaces:**
- Consumes: DMA2 Stream2、SPI1 TX。
- Produces:

```c
typedef void (*LCD_DmaDoneCallback_t)(void);
HAL_StatusTypeDef LCD_DrawBufferDMA(uint16_t x0, uint16_t y0,
                                    uint16_t x1, uint16_t y1,
                                    const uint16_t *pixels);
void LCD_SetDmaDoneCallback(LCD_DmaDoneCallback_t callback);
bool LCD_DmaIsBusy(void);
```

- [ ] **Step 1: 先用阻塞版本证明坐标和长度正确**

`HAL_SPI_Transmit(&hspi1, (uint8_t *)pixels, pixel_count * 2U, HAL_MAX_DELAY);`

- [ ] **Step 2: 切换为 DMA**

设置地址窗口后调用：

```c
HAL_SPI_Transmit_DMA(&hspi1,
                     (uint8_t *)pixels,
                     (uint32_t)pixel_count * 2U);
```

- [ ] **Step 3: 在 `HAL_SPI_TxCpltCallback()` 中只做完成通知**

等待 `SPI_FLAG_BSY` 清零后调用已注册回调；不要在回调里绘制 UI、打印日志或进行软 I2C 访问。

- [ ] **Step 4: 增加忙状态保护**

同一时刻只允许一个 DMA 刷屏事务；若忙，返回 `HAL_BUSY`。后续 LVGL 适配层必须正确处理这个返回值。

- [ ] **Step 5: 总线速率逐级提升**

12.5 Mbit/s 稳定后改为 `SPI_BAUDRATEPRESCALER_4`（25 Mbit/s），最后改为 `SPI_BAUDRATEPRESCALER_2`（50 Mbit/s）。每一级都重复整屏纯色和边框测试 20 次。

- [ ] **Step 6: 验收并提交**

Expected: DMA 刷完整屏后回调只触发一次；无残影、无越界、无卡死。提交：`feat: add dma lcd flush path`.

---

## Task 6: 移植 LVGL 8.2 显示层

**Files:**
- Copy: `Middlewares/LVGL/GUI/lvgl/**`
- Copy: `Middlewares/LVGL/GUI/lv_conf.h`
- Create: `Middlewares/LVGL/GUI/porting/lv_port_disp.h`
- Create: `Middlewares/LVGL/GUI/porting/lv_port_disp.c`
- Modify: 工程 include paths 和源文件列表
- Modify: `Core/Src/main.c`

**Interfaces:**
- Consumes: `LCD_DrawBufferDMA()`、`LCD_SetDmaDoneCallback()`。
- Produces: `void lv_port_disp_init(void);`，并向 LVGL 注册 240 x 280 显示驱动。

- [ ] **Step 1: 配置 `lv_conf.h`**

```c
#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 1
#define LV_MEM_SIZE (24U * 1024U)
#define LV_USE_LOG 1
#define LV_LOG_PRINTF 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1
#define LV_USE_ASSERT_STYLE 1
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_24 1
```

第一版先用单缓冲；确认稳定后再改成双缓冲。`24 KB` 对最小主页足够，后续页面变复杂再增大，避免一开始就占用过多 SRAM。

- [ ] **Step 2: 配置编译路径**

至少加入：

```text
Middlewares/LVGL/GUI
Middlewares/LVGL/GUI/lvgl
Middlewares/LVGL/GUI/lvgl/src
Middlewares/LVGL/GUI/porting
BSP/LCD
```

- [ ] **Step 3: 实现 `disp_flush()`**

```c
static void disp_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *px_map)
{
    if (LCD_DrawBufferDMA(area->x1, area->y1, area->x2, area->y2,
                          (const uint16_t *)px_map) != HAL_OK)
    {
        lv_disp_flush_ready(drv);
    }
}
```

DMA 完成回调中保存当前 `lv_disp_drv_t *` 并调用：

```c
lv_disp_flush_ready(g_disp_drv);
```

必须保证每次 `flush_cb` 恰好对应一次 `lv_disp_flush_ready()`。

- [ ] **Step 4: 初始化顺序**

```c
ST7789_Init();
LCD_Backlight_Set(30);
lv_init();
lv_port_disp_init();
```

主循环中周期调用：

```c
lv_tick_inc(1);
lv_task_handler();
HAL_Delay(1);
```

`HAL_Delay(1)` 只是裸机验证写法；接入 FreeRTOS 后改为任务延时。

- [ ] **Step 5: 最小 LVGL 验收**

创建全屏对象，背景依次设为红、绿、蓝，再创建一个居中标签 `OV-Watch`。Expected: 颜色正确、标签清晰、刷新无闪烁、无 LVGL assert。

- [ ] **Step 6: 验收并提交**

提交：`feat: port lvgl to st7789 dma display`.

---

## Task 7: 实现最小手表主页

**Files:**
- Create: `User/GUI_App/ui.h`
- Create: `User/GUI_App/ui.c`
- Create: `User/GUI_App/ui_home.h`
- Create: `User/GUI_App/ui_home.c`
- Create: `User/GUI_App/ui_fonts.h`
- Modify: `Core/Src/main.c`

**Interfaces:**
- Consumes: LVGL 显示驱动。
- Produces: `void UI_Init(void); void UI_UpdateTime(const char *time, const char *date);`

- [ ] **Step 1: 先做静态主页**

主页只包含：时间 `12:34`、日期 `2026-11-16`、固定电池图标、固定步数占位、版本号。暂不接真实传感器。

- [ ] **Step 2: 中文字体按需裁剪**

不要直接复制全部大字体；先用 Montserrat 数字和英文完成主页，中文菜单使用 LVGL 字体转换工具按实际字符集生成。避免 100 px 字体造成 Flash 快速膨胀。

- [ ] **Step 3: UI 更新接口**

UI 层只接受字符串和数值，不直接读 RTC、I2C 或传感器。后续传感器数据变化时不修改 UI 内部结构。

- [ ] **Step 4: 验收**

Expected: 主页稳定显示；时间格式正确；重启后 UI 自动重建；无堆内存耗尽。

- [ ] **Step 5: 验收并提交**

提交：`feat: add minimal watch home screen`.

---

## Task 8: 接入 RTC 时间和日期

**Files:**
- Create: `User/Services/time_service.h`
- Create: `User/Services/time_service.c`
- Modify: `Core/Src/rtc.c` 仅在 `USER CODE` 区域
- Modify: `Core/Src/main.c`
- Modify: `User/GUI_App/ui_home.c`

**Interfaces:**
- Consumes: `hrtc`。
- Produces:

```c
void TimeService_Init(void);
bool TimeService_Read(RTC_TimeTypeDef *time, RTC_DateTypeDef *date);
void TimeService_Format(RTC_TimeTypeDef *time, RTC_DateTypeDef *date,
                        char *time_buf, size_t time_len,
                        char *date_buf, size_t date_len);
```

- [ ] **Step 1: 初始化一次 RTC 日期时间**

首次上电设置编译时间或固定时间；之后保持 RTC 后备域供电，不每次复位都覆盖用户设置。

- [ ] **Step 2: 每 500 ms 读取并格式化**

```c
snprintf(time_buf, time_len, "%02u:%02u", time->Hours, time->Minutes);
snprintf(date_buf, date_len, "%04u-%02u-%02u",
         2000U + date->Year, date->Month, date->Date);
```

- [ ] **Step 3: 只在分钟变化时更新 LVGL 标签**

减少重复重绘，避免整屏刷新。

- [ ] **Step 4: 验收**

Expected: 断电保持 RTC 后备供电时时间连续；分钟跳变正确；不因每秒刷新造成闪烁。

- [ ] **Step 5: 验收并提交**

提交：`feat: show rtc time on home screen`.

---

## Task 9: 接入基础输入和页面切换

**Files:**
- Create: `BSP/KEY/key.h`
- Create: `BSP/KEY/key.c`
- Create: `BSP/TOUCH/cst816.h`
- Create: `BSP/TOUCH/cst816.c`
- Create: `User/GUI_App/page_manager.h`
- Create: `User/GUI_App/page_manager.c`
- Modify: `User/GUI_App/ui.c`

**Interfaces:**
- Consumes: PA5 用户键、PA4 WAKE 电源键状态；CST816 软 I2C 轮询。
- Produces:

```c
typedef enum { KEY_EVENT_NONE, KEY_EVENT_PREV, KEY_EVENT_HOME } KeyEvent_t;
KeyEvent_t Key_Scan(void);
bool Touch_Read(uint16_t *x, uint16_t *y, bool *pressed);
void PageManager_Init(void);
void PageManager_Push(Page_t *page);
void PageManager_Back(void);
void PageManager_Home(void);
```

- [ ] **Step 1: 先实现按键，不接触摸**

按键只在释放时产生一次事件；3 到 5 ms 消抖。验证短按、长按、连续按不会重复触发。

- [ ] **Step 2: 再实现触摸的软 I2C 基础读写**

PB4/PB6 使用开漏输出和上拉；读 SDA 前切换为输入。先读 `CST816` 芯片 ID 或手指数量，确认总线有响应，再接 LVGL。原理图确认 `TP_INT` 未接 MCU，因此不设计触摸中断流程。

- [ ] **Step 3: 接入 LVGL pointer input**

`touchpad_read()` 每帧只读一次手指数量；按下时再读坐标。由于没有触摸中断，读取周期保持 10-20 ms，并在 I2C 失败时返回 released。禁止在 LVGL 的 `flush_cb` 或 DMA 中断中访问触摸 I2C。

- [ ] **Step 4: 做两页最小页面栈**

主页 -> 菜单页 -> 返回。只实现 `Push`、`Back`、`Home`，不做复杂动画和手势。

- [ ] **Step 5: 验收**

Expected: 按键和触摸均能切换页面；快速按键不丢事件；触摸坐标与显示方向一致；软 I2C 不阻塞 DMA 刷屏。

- [ ] **Step 6: 验收并提交**

提交：`feat: add basic key touch input and page switching`.

---

## Task 10: 引入 FreeRTOS 并拆分任务

**Files:**
- Modify: `Project3_OVWatch.ioc`
- Generated: `Core/Src/freertos.c`
- Create: `User/Tasks/display_task.h`
- Create: `User/Tasks/display_task.c`
- Create: `User/Tasks/input_task.h`
- Create: `User/Tasks/input_task.c`
- Create: `User/Tasks/time_task.h`
- Create: `User/Tasks/time_task.c`
- Modify: `Core/Src/main.c`
- Modify: `Core/Inc/FreeRTOSConfig.h` 仅在 `USER CODE` 区域

**Interfaces:**
- Consumes: 已验证的显示、RTC、按键、触摸驱动。
- Produces: 三个独立任务，显示任务独占 LVGL。

- [ ] **Step 1: 在 CubeMX 中启用 FreeRTOS/CMSIS-RTOS v2**

将 HAL Timebase 改为 TIM1；保留 SysTick 给 FreeRTOS；启用 `configUSE_TICK_HOOK=1`。

- [ ] **Step 2: 建立三个任务**

| 任务 | 优先级 | 职责 |
|---|---|---|
| DisplayTask | Normal | 独占调用 `lv_task_handler()`，处理 UI 刷新 |
| InputTask | Normal | 扫描按键/触摸，向队列发送事件 |
| TimeTask | Low | 每 500 ms 读取 RTC 并更新显示模型 |

- [ ] **Step 3: LVGL tick**

在 FreeRTOS tick hook 中调用 `lv_tick_inc(1)`；不要在多个任务或中断中重复增加 tick。

- [ ] **Step 4: 并发约束**

只有 DisplayTask 可以创建、删除或修改 LVGL 对象；其他任务通过消息队列发送数据。DMA 完成回调只通知显示任务。

- [ ] **Step 5: 验收**

Expected: 连续运行 30 分钟无 HardFault、无栈溢出、无 LVGL assert；FreeRTOS 高水位显示各任务栈至少有 20% 余量。

- [ ] **Step 6: 验收并提交**

提交：`feat: run display stack on freertos`.

---

## Task 11: 后续扩展接口（本期只保留，不实现算法）

**Files:**
- Create: `User/Services/health_service.h`
- Create: `User/Services/motion_service.h`
- Create: `User/Services/env_service.h`
- Create: `User/Services/power_service.h`

**Interfaces:**
- Consumes: 后续 BSP 驱动。
- Produces: 稳定数据模型，例如 `HealthData_t`、`MotionData_t`、`EnvData_t`、`PowerData_t`。

- [ ] **Step 1: 先返回固定假数据**

```c
typedef struct { uint16_t heart_rate; uint8_t spo2; bool valid; } HealthData_t;
typedef struct { uint32_t steps; bool wrist_raised; } MotionData_t;
```

- [ ] **Step 2: 用假数据完成 UI 页面**

让页面、数据流和刷新机制先通过测试，再替换为真实传感器。这样心率/运动算法不会阻塞基础显示开发。

- [ ] **Step 3: 后续模块独立立项**

心率、运动检测、蓝牙 OTA、低功耗、看门狗、传感器融合分别建立独立计划，每个模块都使用自己的输入数据和验收标准。

---

## 验收测试矩阵

| ID | 测试 | 操作 | 通过标准 |
|---|---|---|---|
| T01 | 编译 | Clean + Build | 0 error，无新增关键 warning |
| T02 | 下载 | ST-Link 烧录 | 可连接、可重复烧录 |
| T03 | 电源 | 限流电源上电并松开电源键 | PA3 及时拉高，TPS63020 持续输出 3.3 V |
| T04 | GPIO | 测量 RST/CS/DC | 电平符合初始化时序 |
| T05 | SPI | 发送测试字节 | SCK/MOSI 波形正确 |
| T06 | LCD 初始化 | 上电 10 次 | 每次均显示已知图案 |
| T07 | 颜色 | 红/绿/蓝/黑/白 | 无红蓝互换、无断层 |
| T08 | 方向 | 画边框和坐标 | 无 Y=20 偏移、方向正确 |
| T09 | 背光 | 0/5/30/60/100% | 单调、无闪、无啸叫 |
| T10 | DMA | 全屏刷新 20 次 | 每次完成回调一次，无卡死 |
| T11 | LVGL | 标签和彩色对象 | 清晰、无 assert、无花屏 |
| T12 | RTC | 跨分钟观察 | 时间连续、格式正确 |
| T13 | 输入 | PA5 按键和 PB4/PB6 触摸轮询 | 坐标正确、无重复事件、无 I2C 卡死 |
| T14 | RTOS | 30 分钟运行 | 无 HardFault、无栈溢出 |
| T15 | 内存 | 查看 map 和 LVGL 内存统计 | SRAM、LVGL heap、任务栈有余量 |
| T16 | 时钟 | 检查 RCC 配置和示波器 | 使用 HSI/PLL 100 MHz，无 HSE 等待 |
| T17 | 触摸中断 | 检查 TP_INT 网络 | 确认未接 MCU，固件不依赖 EXTI |
| T18 | 看门狗 | PB1 保持高、PB2 不翻转 | 首版外部看门狗保持关闭 |

## 需要提前补充的硬件和工程资料

1. **确认实物版本**：原理图、PCB 和代码对应的是 V2.4 系列；不同版本可能有引脚或电源差异。
2. **准备调试工具**：ST-Link、逻辑分析仪或至少示波器、可限流稳压电源、万用表。
3. **固定工具链**：当前工程是 STM32CubeIDE/GCC；若使用 Keil，请从同一个 `.ioc` 生成 MDK-ARM 工程并停止维护两套工程。
4. **屏幕供电和背光电流**：先确认面板是 3.3 V 逻辑、背光 LED 的限流电路与 PWM 极性，避免直接 GPIO 驱动背光。
5. **LVGL 内存预算**：先从 24 KB heap + 单缓冲开始；加入更多页面和字体后逐步增大，不能等到出现 assert 才处理。
6. **字体和图片资源**：使用 LVGL 字体转换工具按字符集裁剪；大字体、图标和背景图应作为独立资源评估 Flash 占用。
7. **启动和烧录策略**：先做无 Bootloader 的 APP 直烧版本；Bootloader、IAP、蓝牙 OTA 作为后续独立任务。
8. **低功耗和看门狗**：显示链路稳定后再加入 Stop/Standby、RTC 唤醒和外部 TPS3823；首版 PB1 保持高电平关闭看门狗，避免启动阶段反复复位。
9. **许可证**：如果复用原工程的 BSP/UI/字体资源，保留版权和 GPL-3.0 声明；如果未来商业化闭源，需要重新实现相关代码或获得授权。
10. **每阶段提交**：每个 Task 通过验收后再提交，确保出现显示回归时可以快速定位到某一层。

## 推荐实施节奏

| 阶段 | 预计投入 | 主要产出 |
|---|---:|---|
| CubeMX + 裸机点亮 | 1-2 天 | 屏幕、背光、SPI、DMA 可控 |
| 图形自检 + LVGL 移植 | 2-3 天 | 彩色区域、标签、最小主页 |
| RTC + 按键/触摸 | 1-2 天 | 时间显示和简单页面切换 |
| FreeRTOS 整理 + 稳定性测试 | 1-2 天 | 任务化、长时间运行验证 |
| 传感器和算法 | 后续独立计划 | 不阻塞基础显示版本 |

## 当前建议的下一步

先完成 Task 0 和 Task 1，不要同时接 LVGL 和传感器。第一块里程碑只要求“电源能保持、屏幕背光可控、SPI 波形正确、能显示纯色和边框”。该里程碑通过后，再进入 LVGL。





