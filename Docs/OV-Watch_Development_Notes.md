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
BSP/           板级驱动：delay、lcd、soft_i2c、touch、mpu6050、aht21、debug
Task/          FreeRTOS 任务：task_touch、task_display、config.h
UI/            SquareLine 1.6.3 生成页面 + ui_navigation
UserLib/       LVGL 8.3.11、FreeRTOS、eMPL（DMP）
```

- 显示任务独占 LVGL，所有 `lv_*` 只在 `TaskDisplay` 中调用。
- 触摸任务独立采样 CST816，通过单槽队列把状态和手势交给显示任务。
- MPU6050 和 AHT21 共用一条软件 I2C 总线 `sensor_i2c`，用两层互斥锁保护。

### 1.3 当前构建状态

```text
0 Error(s), 23 Warning(s)
Code=132396 RO-data=216424 RW-data=872 ZI-data=83440
```

Warning 全部来自 LVGL / eMPL 第三方库，BSP 自研模块 0 警告。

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
| TaskTouch | 2 | 512 words | 10 ms | CST816 采样、手势门控、发布状态 |
| TaskDisplay | 1 | 2048 words | 5~30 ms | LCD、LVGL、页面导航 |
| Idle | 0 | 128 words | 事件驱动 | 静态分配 |

- 触摸 -> 显示：单槽触摸状态队列 + 单槽手势队列。
- LVGL 非线程安全，其他任务只能通过队列或任务通知向显示任务发送事件，不能直接调用 `lv_*`。

### 2.4 软件 I2C 与互斥锁

**两条独立总线：**

| 总线 | 实例 | 引脚 | 使用设备 |
|---|---|---|---|
| 触摸总线 | `s_touch_i2c` | PB4 / PB6 | CST816 |
| 传感器总线 | `sensor_i2c` | PB13 / PB14 | MPU6050、AHT21 |

**两层锁模型（传感器总线）：**

```text
设备事务锁（mpu_mutex / aht21_mutex）
        ↓ 先获取
总线锁（sensor_i2c.mutex）
        ↓ 后获取
```

- `sensor_i2c.mutex`：soft_i2c 在单次 I2C 事务内获取，所有共用设备共享。
- `mpu_mutex`：保护 MPU 初始化全程和 `dmp_read_fifo`。
- `aht21_mutex`：保护 AHT21 的完整测量流程（触发 -> 等待 -> 轮询 -> 读数据）。
- 锁顺序固定为“设备锁 -> 总线锁”，禁止反向获取，避免死锁。
- 锁创建：`MPU_MutexCreate()`、`AHT_CreateMutex()` 在调度器启动后创建；未创建时对应 API 直接返回错误。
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

---
## 四、待验证事项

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
