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
| 气压 | SPL06-001，同传感器共享总线 | PB13=SDA、PB14=SCL |
| 心率 | EM7028，同传感器共享总线 | PB13=SDA、PB14=SCL、PB12=INT、PB15=LED_EN（四颗外部绿光 LED） |
| EEPROM | BL24C02F，独立软件 I2C | PA11=SDA、PA12=SCL |
| 调试 | USART1，115200 8N1 | PA9=TX、PA10=RX |
| 电源/按键 | - | PA3=PWR_EN、PA4=WAKE、PA5=KEY1、PA8=BLE_EN、PB15=LED_EN |

屏幕固定参数：RGB565、LVGL 16 位色深、可见区 Y 偏移 20、SPI 初始 12.5 MHz。

### 1.2 软件架构

```text
Core/          CubeMX 生成，只改 USER CODE 区域
BSP/           板级驱动：delay、lcd、soft_i2c、sensor_i2c、touch、bl24c02f、mpu6050、aht21、barometer、heartrate、wdog、ui_debug
Task/          FreeRTOS 任务：task_init、task_input、task_display、task_sensor、config.h
UI/            SquareLine 1.6.3 生成页面 + ui_navigation + ui_sensor_view
UserLib/       LVGL 8.3.11、FreeRTOS、eMPL（DMP）
```

- 显示任务独占 LVGL，所有 `lv_*` 只在 `TaskDisplay` 中调用。
- 输入任务统一采样 CST816 等输入源，通过单槽队列把状态和手势交给显示任务。
- MPU6050、AHT21、SPL06-001 和 EM7028 共用一条软件 I2C 总线 `sensor_i2c`，用两层互斥锁保护。

### 1.3 当前构建状态

```text
0 Error(s), 24 Warning(s)
Code=163596 RO-data=231452 RW-data=1232 ZI-data=97448
```

当前工程完整编译通过。24 条警告来自 LVGL 上游、heartrate 驱动以及尚未接入页面生命周期流程的 `UiNavigation_DestroyPage()`，本轮滑块手势修复没有新增警告。

---

## 二、开发进度

### 2.1 显示与 LVGL

- ST7789 驱动在 `BSP/Src/lcd.c`，坐标统一在驱动内加 20 像素 Y 偏移。
- LVGL 8.3.11，16 位色深，`LV_COLOR_16_SWAP=0`。
- lv_port_disp.c 支持 16/32 位色深，当前使用 16 位路径。
- 当前显示链路使用双 10 行绘制缓冲和整区域异步 DMA，详见 2.12。
- SquareLine 导出的页面在 `UI/`；19 张图片中 17 张为 `LV_IMG_CF_INDEXED_8BIT`，`face.png` 和 `setting.png` 保留 `LV_IMG_CF_TRUE_COLOR_ALPHA`。
- 气压计图标 `barometer.png` 为 25×25，原始像素只有 162 种 RGBA 颜色，已无损转换为 8 位索引色（1024 字节 Palette + 625 字节索引）。
- SquareLine 重新导出可能把该图片恢复为 True Color Alpha，并覆盖 `ui.h` 的声明；导出后需重新转换，并确认 `ui_img_barometer_png.c`、`ui.h`、`CMakeLists.txt` 和 `filelist.txt` 均保留。
- 重新导出时保持 LVGL 8.3.11 + 16 位色深，并确认 `ui.h` 的 `LV_IMG_DECLARE()` 与图片文件一致。

### 2.1.1 True Color Alpha 转 Indexed 8-bit

- 转换脚本：`Docs/lvgl_tc_alpha_to_indexed8.py`，只使用 Python 标准库；完整中文说明见 [LVGL_TrueColorAlpha_to_Indexed8_Guide.md](LVGL_TrueColorAlpha_to_Indexed8_Guide.md)。
- 当前脚本针对 LVGL 16 位色深、`LV_IMG_CF_TRUE_COLOR_ALPHA` 的 C 数组；每个像素为 `RGB565 低字节 + RGB565 高字节 + Alpha`。
- 转换步骤：
  1. 从 `lv_img_dsc_t` 找到宽高、图片数组和格式；
  2. 将 RGB565 扩展为 RGB888，并保留 Alpha；
  3. 统计 RGBA 唯一色，存在透明黑时放到索引 0，否则索引 0 使用首个实际颜色；
  4. 生成 1024 字节 BGRA Palette 和每像素 1 字节的索引数据；
  5. 回读转换结果并逐像素比较，任何差异都会拒绝写入。
- 脚本不做有损量化；RGBA 唯一色最多 256 种，超过时直接报错。
- `LV_COLOR_16_SWAP=0` 使用默认参数，`LV_COLOR_16_SWAP=1` 时增加 `--swap`。
- 一个 C 文件必须只包含一个 `lv_img_dsc_t`；多图片文件会被拒绝，避免转换时丢失其他图片。
- 使用示例：

```powershell
# 只检查颜色数、数据长度和回读一致性
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --check

# 生成新文件 foo_indexed8.c
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c

# 原地转换，并保留 foo.c.bak
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --in-place --backup
```

- 回归测试：`Tests/lvgl_image/run_tests.ps1`。

### 2.2 UI 导航

- 导航集中在 `UI/ui_navigation.c/.h`，页面点击和手势都走导航接口。
- 当前 11 个页面：Home、Setting、Clock、Calendar、Timer、Environment、Heartrate、Compass、Config、Info、TouchCal。
- 页面懒加载：首次进入时创建，之后保留在 LVGL 内存池。
- 导航规则：
  - Home 上滑 / 右滑 -> Setting；
  - 非 Home 右滑 -> 返回上一页；
  - 按压对象为滑块时，本次滑动手势交给控件，不触发页面切换；
  - Setting 列表点击 -> 对应功能页；
  - Setting 中的“设置” -> Config，“详细信息” -> Info。
- Home 的三个图片按钮（温度/湿度/心率）必须走 `UiNavigation_GoTo()`，不能直接调用 `_ui_screen_change()`。

### 2.3 任务划分

| 任务 | 优先级 | 栈 | 周期 | 职责 |
|---|---:|---:|---:|---|
| TaskInit | 4 | 512 words | 启动一次 | 板级硬件初始化、创建其他任务、删除自身 |
| TaskDisplay | 2 | 2048 words | 5~30 ms | LVGL、页面导航、加载并启动触摸校准 |
| TaskInput | 1 | 512 words | 10 ms | CST816 等输入源采样、手势门控、发布状态 |
| TaskEnvironment | 1 | 256 words | 1000 ms（待定） | AHT21 温湿度读取并发布最新值 |
| TaskBarometer | 1 | 256 words | 1000 ms（可独立调整） | SPL06-001 气压读取并发布最新值 |
| TaskMotion | 1 | 256 words | 20 ms（待定） | MPU6050 FIFO 读取并发布最新值 |
| Idle | 0 | 128 words | 事件驱动 | 静态分配 |

- 输入 -> 显示：单槽触摸状态队列 + 单槽手势队列；后续按键事件可继续在输入任务内扩展。
- 温湿度 -> 显示：单槽 AHT21 最新值队列，显示任务消费后刷新首页 Arc 和环境页温湿度区域。
- 气压 -> 显示：独立单槽气压队列，显示任务消费后只刷新环境页气压 Bar 和文本。
- 运动传感器 -> 后续动作：单槽 MPU6050 最新值队列，当前只发布数据，尚未接入抬腕/计步动作。
- AHT21 和 MPU6050 使用独立任务及周期，慢速 AHT21 测量不会阻塞高频 MPU6050 读取。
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
- `soft_i2c`、`SensorI2C_Init()` 和各传感器驱动的状态型接口统一返回 `Sensor_Status_t`，总线层与设备层使用同一套错误码。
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
- AHT21 的结果读取必须直接发送 I2C 读地址 `0x71`，使用 `Soft_I2C_ReceiveBytesDirect()`；不能使用带寄存器地址的通用 `Soft_I2C_ReceiveBytes()`，否则会多发送一个写地址阶段并导致数据错位、CRC 校验失败。
- 全程由 `aht21_mutex` 保护，避免多任务并发打乱测量状态或数据。
- 对外接口统一返回 `Sensor_Status_t`，调用方使用 `SENSOR_OK` 判断成功。

### 2.7 LCD 诊断标记

- `BSP/Src/ui_debug.c` + `BSP/Inc/ui_debug.h` 提供无串口调试接口；完整使用指南见 [UI_Debug_Usage.md](UI_Debug_Usage.md)。
- 任意任务可调用 `UiDebug_ReportError(code)` 上报错误码，`code` 为 0 时清除标记。
- 错误标记显示在 Home 左上角：8x8 红点 + `E<code>` 文本，不遮挡日期、时间和电量。
- 上报函数只记录待处理状态，不直接操作 LVGL；显示任务每轮调用 `UiDebug_Process()` 完成绘制。
- Keil 工程中 `ui_debug.c` 位于 `Application/User/BSP` 分组，`BSP/Inc` 已在全局头文件搜索路径中。
- 当前临时诊断轨迹已经接入传感器链路，屏幕最终停留的错误码表示最后一次到达的环节：

| 错误码 | 含义 |
|---|---|
| 1 | SensorI2C 初始化失败 |
| 2 / 3 | AHT21 队列 / 任务创建失败 |
| 4 / 5 | 气压计队列 / 任务创建失败 |
| 6 | MPU6050 初始化失败 |
| 10 | AHT21 初始化成功 |
| 11 | AHT21 任务创建成功 |
| 12 | 气压计任务创建成功 |
| 13 | SPL06-001 初始化成功 |
| 14 | 气压计任务启动 |
| 15 | 气压数据已发布到队列 |
| 20 | AHT21 任务启动 |
| 21 | 开始一次 AHT21 读取 |
| 22 | AHT21 读取成功 |
| 23 | 温湿度数据已发布到队列 |
| 31 / 32 / 36 / 37 / 38 | AHT21 读取返回通用错误：设备锁 / I2C / 参数 / CRC / 超时（`30 + 返回值`） |
| 40 / 41 | 显示任务收到温湿度数据 / 温湿度区域更新完成 |
| 42 / 43 | 显示任务收到气压数据 / 气压区域更新完成 |
| 51 / 52 | AHT21 初始化返回通用错误：设备锁 / I2C（`50 + 返回值`） |
| 71～78 | 气压读取返回通用错误（`70 + 返回值`） |
| 81～88 | 气压初始化返回通用错误（`80 + 返回值`） |

- 诊断期间成功阶段也会显示诊断码；若温湿度和气压都在同一轮更新，最后通常停留在 `E43`，仅温湿度更新时停留在 `E41`。

### 2.8 SPL06-001 气压传感器

- 驱动文件：`BSP/Src/barometer.c`、`BSP/Inc/barometer.h`；原空壳 `air_pressure.h` 已删除。
- I2C 地址为 `0x76`，与主控板原理图中 SDO 经 10 kΩ 下拉到 GND 的配置一致。
- 当前配置：压力和温度均为 4 Hz，压力 64 倍过采样、温度单次过采样，模式为连续测量压力和温度。
- 压力过采样大于 8 倍，初始化时写入 `CFG_REG = 0x04`（`P_SHIFT=1`）；温度使用单次过采样，因此不打开 `T_SHIFT`。
- 初始化会轮询 `COEF_RDY + SENSOR_RDY`，读取并解析 18 字节校准系数；其中 c0/c1 为 12 位有符号数，c00/c10 为 20 位有符号数。
- 读取时要求 `PRS_RDY + TMP_RDY` 同时置位，并将 24 位原始数据按有符号数处理。
- 驱动输出 `pressure_comp` 的单位为 Pa；`ui_sensor_view` 在刷新界面前除以 100 转换为 hPa。
- 初始化接口为 `Barometer_Init()`；业务读取接口为 `Barometer_Read(&data)`，一次设备锁内完成就绪检查、原始值读取、补偿和结果拷贝，输出压力单位为 Pa、温度单位为摄氏度。
- 错误码遵循统一约定：`1=设备锁`、`2=I2C`、`3=产品 ID`、`4=数据未就绪`、`5=未初始化`、`6=参数错误`、`7=CRC`、`8=超时`。
- 主机侧测试覆盖产品 ID、校准系数位域、`P_SHIFT`、测量配置、状态位、I2C 错误、24 位符号扩展、压力/温度补偿和统一读取接口。
- 主机侧回归测试位于 `Tests/barometer/`，运行 `.\Tests\barometer\run_tests.ps1`；当前 `failures=0`。
- 当前尚未接入 `TaskInit`、`TaskSensor` 和 UI，后续需要按独立传感器任务的方式接入。

### 2.9 EM7028 心率传感器

- 驱动文件：`BSP/Src/heartrate.c`、`BSP/Inc/heartrate.h`；规格书位于 `Docs/心率/心率传感器_EM7028_英文规格书.PDF`。
- 硬件连接：传感器使用公共软件 I2C，7 位地址 `0x24`；`PB13=SDA`、`PB14=SCL`、`PB12=INT`。芯片内部 LED1/LED2 引脚在原理图中未连接，实际四颗绿光 LED 由 `PB15/LED_EN` 经三极管驱动，高电平点亮。
- 初始化流程：等待上电稳定 -> 软件复位 -> 校验 PID `0x36` -> 关闭 HRS1/HRS2 -> 关闭中断。初始化阶段不选择模式，也不写 `HRS1_CTRL`/`HRS2_CTRL`，结束后模式为 `HEARTRATE_MODE_NONE`。
- 工作模式由 `HeartRate_Start(mode)` 在运行时选择，三种状态如下：
  - `HEARTRATE_MODE_NONE`：HRS1/HRS2 全部关闭，外部 LED 关闭，最低功耗；`HeartRate_ReadData()` 返回 `SENSOR_ERR_NOT_READY`。
  - `HEARTRATE_MODE_LOW_POWER`：HRS2 脉冲模式，1.6 s 周期、128 count 脉宽、全部像素、增益 1，外部 LED 保持关闭；读取 `0x20~0x27`。
  - `HEARTRATE_MODE_HIGH_PRECISION`：HRS1 连续模式，增益 5、量程 8、25 ms、16 bit，`HRS1_CTRL = 0xE7`；自动打开外部四颗绿光 LED，读取 `0x28~0x2F`。
- `HeartRate_Stop()` 会同时关闭 HRS1/HRS2 和外部 LED，并回到 `HEARTRATE_MODE_NONE`。切换模式时也会先关闭上一模式，避免两路同时工作。
- `HeartRate_ReadData()` 根据当前模式读取对应的 8 字节数据，按低字节在前组合成四个 16 位原始通道值，并在返回结构体中标记数据来源模式。该接口输出的是 ADC 原始计数值，不是 BPM，也不会自行切换模式或改变 LED。
- 本板原理图中 EM7028 内部 LED1/LED2 未连接，因此低功耗 HRS2 模式只关闭外部 LED、使用芯片自身脉冲时序，适合作为低功耗后台/环境检测；真正进行 PPG 心率主动测量时应使用 `HEARTRATE_MODE_HIGH_PRECISION`。
- 典型调用顺序：`HeartRate_Init()` -> 平时 `HeartRate_Start(HEARTRATE_MODE_LOW_POWER)` -> 主动测量前 `HeartRate_Start(HEARTRATE_MODE_HIGH_PRECISION)` -> 测量结束 `HeartRate_Stop()`。重复调用 `HeartRate_Start()` 会自动切换模式并关闭上一模式。
- 驱动对外接口：`HeartRate_Init()`、`HeartRate_Start()`、`HeartRate_Stop()`、`HeartRate_GetMode()`、`HeartRate_ReadData()`、`HeartRate_SetLedEnabled()` 和 `HeartRate_SoftReset()`；设备操作由 `s_heartrate_mutex` 串行化，I2C 总线锁仍由 `soft_i2c` 管理。
- 主机侧测试位于 `Tests/heartrate/`，运行 `.\Tests\heartrate\run_tests.ps1`，覆盖初始化不选模式、两种模式启动/切换/停止、HRS1/HRS2 数据来源、LED 状态、复位和 I2C 错误路径。
- 当前只完成底层驱动，尚未接入 `TaskInit`、`TaskSensor` 和 UI；BPM 峰值检测/滤波算法需要后续根据实测波形确定。

### 2.10 传感器驱动错误码约定

- 公共定义位于 `BSP/Inc/sensor_status.h`，统一返回类型为 `Sensor_Status_t`（底层为 `uint8_t`）。
- `0` 固定表示成功，失败只使用正整数，不再使用负数错误码。
- `1~15` 为跨驱动通用错误，`16+` 为驱动私有错误，避免不同驱动对同一个数字赋予不同含义。
- 适用对象包括 `soft_i2c`、`sensor_i2c`、AHT21、SPL06-001、EM7028、MPU6050，以及 CST816S 触摸驱动中的状态型接口；寄存器值、手指数等数据返回接口不套用该约定。
- 调用方必须与 `SENSOR_OK` 比较，不应再写裸 `0`。

| 返回值 | 枚举 | 含义 |
|---|---|---|
| 0 | `SENSOR_OK` | 成功 |
| 1 | `SENSOR_ERR_MUTEX` | 设备锁或总线锁不可用 |
| 2 | `SENSOR_ERR_I2C` | I2C 事务失败 |
| 3 | `SENSOR_ERR_ID` | 器件 ID 不匹配 |
| 4 | `SENSOR_ERR_NOT_READY` | 数据或 FIFO 尚无可用内容 |
| 5 | `SENSOR_ERR_NOT_INITIALIZED` | 驱动尚未初始化 |
| 6 | `SENSOR_ERR_PARAM` | 参数错误 |
| 7 | `SENSOR_ERR_CRC` | 数据校验失败 |
| 8 | `SENSOR_ERR_TIMEOUT` | 器件状态等待超时 |
| 16+ | `MPU_ERR_*` | MPU6050 初始化或 FIFO 读阶段错误 |

### 2.11 触摸校准

当前实现采用“单区域 5 次点击 + 固定 X/Y 偏移”的极简校准。它适合修正整屏方向一致的装配偏移，不处理缩放、旋转、轴交换和非线性误差。

**实现结构：**

- 校准逻辑集中在 `BSP/Src/touch.c` 和 `BSP/Inc/touch.h`，不单独创建校准模块。
- `TaskInit()` 调用 `BL24C02F_Init()`，EEPROM 初始化失败时不阻塞启动，校准模块使用零偏移兜底。
- `TaskDisplay()` 在初始化 LVGL 后调用 `Touch_CalLoad()`；无有效记录时自动进入校准页面。
- `UI/screens/ui_TouchCal.c` 提供全屏校准页面，显示 96 x 96 px 目标框、中央红点、提示文字和 `x/5` 进度。
- `UI/screens/ui_Config.c` 增加“触摸校准”按钮，用于已校准设备重新校准。
- 校准期间 `TaskDisplay()` 忽略滑动手势导航，防止校准点击被识别为页面切换。

**校准流程：**

1. `UiTouchCal_Start()` 调用 `Touch_CalBegin()`；该函数先向 EEPROM `0x00` 写入 16 字节零记录，清除旧参数，然后进入校准模式。
2. 校准期间 `Touch_Read()` 返回 CST816 原始坐标，不做偏移转换；正常模式下才应用已保存偏移。
3. 整个校准屏幕接收 `LV_EVENT_CLICKED`，点击坐标通过 `lv_event_get_indev()` 和 `lv_indev_get_point()` 获取。
4. `Touch_CalAddPoint()` 只接受目标框内的原始坐标。目标框中心为屏幕中心 `(120,140)`，半宽/半高为 48 px，即 X 范围 `72..168`、Y 范围 `92..188`。
5. 框外点击不累加，进度保持不变。
6. 第 5 次有效点击后计算 5 次原始坐标的整数平均值，并求：

```text
offset_x = 120 - average_raw_x
offset_y = 140 - average_raw_y
```

7. 偏移限制为 `-60..60`。超限时清空本次累计并回到 `0/5`。
8. 有效结果先更新 RAM 偏移，再写入 BL24C02F 并回读比较；完成约 300 ms 后调用 `Touch_CalEnd()` 并返回上一页面。

**正常触摸转换：**

```text
x_calibrated = clamp(raw_x + offset_x, 0, 239)
y_calibrated = clamp(raw_y + offset_y, 0, 279)
```

偏移在 `Touch_Read()` 返回前应用，因此 `TaskInput`、`lv_port_indev` 和页面导航不需要额外处理校准参数。

**BL24C02F 记录：**

记录固定占用 `0x00..0x0F` 共 16 字节，当前版本号为 1：

| 偏移 | 长度 | 内容 |
| --- | --- | --- |
| 0x00 | 4 | 魔数 `TCAL` |
| 0x04 | 1 | 版本号 `1` |
| 0x05 | 1 | 标志位，当前为 0 |
| 0x06 | 2 | `offset_x`，有符号 16 位小端 |
| 0x08 | 2 | `offset_y`，有符号 16 位小端 |
| 0x0A | 2 | 保留 |
| 0x0C | 2 | CRC16 |
| 0x0E | 2 | 保留 |

- CRC 使用 CRC-16/CCITT-FALSE：多项式 `0x1021`、初值 `0xFFFF`、不反射、不异或。
- CRC 覆盖 `0x00..0x0B`，保存后立即回读并比较全部 16 字节。
- 读取失败、魔数错误、版本错误、CRC 错误或偏移超限时使用零偏移，并在下次启动继续进入校准。
- 保存失败时本次运行仍保留 RAM 中的新偏移，但重启后无法加载，需要重新校准。

**当前限制：**

- 只修正固定平移，不能修正屏幕边缘误差随位置变化的情况。
- 进入重新校准会立即清除旧 EEPROM 记录；校准中途断电或返回时，下次启动会再次要求校准。
- 目标框只覆盖屏幕中心 ±48 px，原始坐标偏差超过约 60 px 时可能无法完成校准。

### 2.12 LCD 双缓冲与 DMA 异步刷新

**实现状态：**代码已实现并通过主机测试与 Keil 构建；实际屏幕效果仍需烧录后验证。

**修改前的问题：**

- LVGL 只有单个 `240 × 10` 绘制缓冲。
- `lv_port_disp.c` 在 `flush_cb` 中逐行转换 RGB565，并逐行调用阻塞式 `Lcd_DrawPixels()`。
- 每个 10 行区域会重复设置约 10 次 LCD 窗口，SPI 发送期间 LVGL 无法准备下一块。
- `Lcd_DrawPixelsAsync()` 虽已存在，但 LVGL 刷新链路没有使用。

**显示移植层：**

- 改为两个 `240 × 10` LVGL 绘制缓冲，总内存 `240 × 10 × 2 × 2 = 9600` 字节。
- `flush_cb` 对整个 `area` 做一次 RGB565 高低字节交换，再调用一次 `Lcd_DrawPixelsAsync()`。
- DMA 完成前不调用 `lv_disp_flush_ready()`，避免 LVGL 复用仍被 DMA 读取的缓冲。
- DMA 完成后，`Lcd_SetFlushCompleteCallback()` 注册的回调执行 `lv_disp_flush_ready()`。
- 底层仍只有一个 SPI DMA 通道；若 LVGL 绘制下一块快于上一块 DMA，会先调用 `Lcd_WaitReady()` 等待。

**LCD 驱动：**

- 新增 LCD 总线互斥锁，保护窗口设置、命令发送和 DMA 启动。
- 新增 DMA 完成二值信号量，支持 `Lcd_WaitReady(timeout_ms)` 等待异步传输结束。
- DMA 完成和错误回调带 `bool success` 参数，能够区分成功与失败。
- `Lcd_DrawPixelsAsync()` 若 DMA 忙碌返回 `LCD_ERR_BUSY`，并在启动失败时恢复 CS 和忙状态。
- `Lcd_DrawPixels()`、`Lcd_FillColor()`、`Lcd_DisplayPower()` 在操作前等待 DMA 空闲，避免同步接口与异步 DMA 抢占 SPI 总线。
- 新增 `LCD_ERR_MUTEX`，用于表达 LCD 事务锁不可用。
- 命令和窗口设置仍使用阻塞 SPI；这些数据只有 1～5 字节，使用 DMA 的收益低于调度和时序开销。像素数据统一使用 DMA。

**性能与资源：**

- 当前 SPI1 时钟为 `100 MHz / 4 = 25 MHz`。
- 一块 10 行区域约 4800 字节，理论传输时间约 1.5 ms。
- 全屏 `240 × 280 × 2 = 134400` 字节，超过 STM32F411CEU6 内部 SRAM，因此不采用全屏双缓冲。
- 当前 Keil 完整构建 `ZI-data = 87848` 字节。

**当前限制：**

- 当前硬件没有 TE/VSYNC 输入；双缓冲和 DMA 能减少条带感与 CPU 阻塞，但不能从物理层面完全消除扫描撕裂。
- 如果烧录后仍有明显撕裂，下一步应确认是否能将 ST7789 TE 接到 MCU GPIO，并在 TE 边沿同步刷新。
- RGB565 字节序在 LVGL 绘制缓冲内原地交换，因此必须保持 `LV_COLOR_16_SWAP=0`。

**测试：**

- `Tests/DisplayPort/test_display_port.c`：验证双缓冲、整区域一次异步 DMA、字节序转换和 flush_ready 时序。
- `Tests/LcdDriver/test_lcd_driver.c`：验证 DMA 忙、等待、完成回调、错误回调和重复启动保护。
- 当前结果：`all display port tests passed`、`all lcd driver tests passed`。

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

### 3.4 设置页右滑亮度滑块会触发返回

**现象**

在设置页（Config）向右拖动“屏幕亮度”滑块时，页面被导航返回上一页，滑块拖动也被中途打断。

**根因**

- 亮度控件 `ui_Slider1` 是横向滑块（`UI/screens/ui_Config.c`），向右拖动是唯一的调高操作。
- CST816 在固件层面把“手指向右划”识别为 `RIGHTGLIDE (0x04)`，并不会因为落在滑块上而改变判定。
- `Touch_FilterGesture()` 每次接触只发布一次滑动手势，`TaskDisplay` 收到后调用 `UiNavigation_GestureChangesPage(RIGHTGLIDE)`；非 Home 页面恒返回 `true`，于是执行 `UiNavigation_Back()`。
- 因此“水平拖动数值控件”和“右滑返回”在纯手势层面无法区分，必须在分发手势前判断按压对象。

**修改**

1. `UserLib/Lvgl/porting/lv_port_indev.c` 新增 `lv_port_indev_slider_drag_active()`：读取指针输入设备的 `act_obj`，用 `lv_obj_check_type()` 判断按压对象是否为 `lv_slider_class`。
2. `Task/Src/task_display.c` 在消费到滑动手势后先查询该接口：按压对象是滑块时把本次手势丢弃，不再进入导航判断，也不再 `lv_port_indev_cancel_press()`。

判定不依赖 `lv_slider_is_dragged()`。手势往往在“滑动被判定”的同一采样帧内上报，而 `dragging` 标志由 LVGL 的 `LV_EVENT_PRESSED` 设置、受事件时序影响；用“按下对象是滑块”作为依据在滑动的第一帧就成立，不会漏判。

这样滑块正常响应拖动全程，松手也不会因为 `wait_until_release` 被吞掉；其他页面或非滑块区域的右滑返回逻辑完全不变。判定范围仅限 `lv_slider_class`，`arc`、`dropdown`、`roller`、`switch` 等控件不受影响。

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
10. 触摸任务和显示任务同时运行时没有明显卡顿；
11. 设置页向右拖动亮度滑块时只调节亮度，不触发返回，滑块全程跟手；
12. 设置页非滑块区域右滑仍能正常返回上一页。

### 4.2 传感器

1. MPU6050 `WHO_AM_I = 0x68`，DMP 初始化成功；
2. 欧拉角随手腕转动合理变化，方向与实物一致；
3. AHT21 温湿度读数合理，CRC 校验通过；
4. SPL06-001 初始化成功，环境页气压 Bar 和文本正常更新；
5. 首页温湿度 Arc 随时间或环境变化同步刷新，稳定运行时不显示 `E34`；
6. 单独禁用气压计或 AHT21 时，另一路传感器对应的 UI 仍能正常刷新；
7. MPU6050、AHT21、SPL06-001 反复交替读取不丢数据、不死锁；
8. 连续运行 2 小时无 HardFault、无 I2C 卡死。

### 4.3 触摸校准

1. 首次启动无有效记录时自动进入校准页面，有有效记录时直接进入首页；
2. 目标框内点击 5 次后进度从 `0/5` 递增到 `5/5`，框外点击不改变进度；
3. 5 次点击平均后得到 X/Y 偏移，偏移在 `-60..60` 范围内；
4. 校准完成后 BL24C02F 记录回读一致，断电重启自动加载偏移；
5. 配置页“触摸校准”按钮可以重新进入校准，并返回配置页；
6. 校准模式下点击和滑动不会触发页面导航，校准结束后点击和滑动恢复正常；
7. EEPROM 读取失败、CRC 错误或版本错误时使用零偏移，并再次进入校准；
8. EEPROM 保存失败时本次运行偏移仍生效，重启后重新校准。

### 4.4 LCD 双缓冲与 DMA 刷新

1. 上电后 LCD 初始化正常，首屏无花屏、黑屏或 DMA 卡死；
2. 页面切换和 Setting 列表滚动比修改前更平滑，没有明显横向条带；
3. 连续快速切换页面时，不出现 `LCD_ERR_BUSY`、等待超时或页面只刷新一半；
4. 触摸点击、滑动手势和显示刷新并行运行时没有明显卡顿；
5. 运行动画、滚动和时钟刷新时，CPU 不再被逐行 SPI 发送长时间阻塞；
6. 连续运行 30 分钟无 HardFault、无 DMA 错误死锁、无画面残留；
7. 若仍有撕裂线，记录出现场景并确认是否需要增加 TE/VSYNC 同步。

---

## 五、后续计划

1. **TaskSensor**：周期读取 AHT21，把温湿度快照交给显示任务。
2. **TaskMotion**：周期读取 MPU6050，判断抬腕 / 静止 / 运动状态，驱动屏幕亮灭。
3. **手腕运动状态**：用 pitch 角 + 加速度判断抬腕，用陀螺角速度模长判断运动/静止。
4. **RTC 时间显示**：主页时间与日期。
5. **电池与电源状态**：电压采集、电量估算、低电量提示。
6. **蓝牙 / 心率算法**：后期按需接入。
7. **触摸校准增强**：当前已实现单区域 5 次平均的固定偏移校准；后续如边缘误差明显，可评估多点仿射校准。

> 运动功能接入时，建议新增独立任务，不要直接在 `TaskDisplay` 中读传感器；数据通过队列或快照传给显示任务，保持 LVGL 单线程访问。
