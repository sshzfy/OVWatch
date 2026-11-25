# OV-Watch 复刻项目开发记录

> 本文件用于记录项目开发进度，以及开发过程中遇到的问题与修改方案。原“基础复刻计划”内容已移除。

---

## 一、开发进度

### 1.1 SquareLine 页面与显示接入

当前页面由 SquareLine Studio 1.6.3 导出，配置如下：

```text
LVGL version: 8.3.11
LV_COLOR_DEPTH: 16
LV_COLOR_16_SWAP: 0
```

Keil 工程直接编译 `UI/images/` 下页面实际引用的 18 张 LVGL 8 图片，不再需要 `lvgl_ui_assets.c` 兼容文件。

其中 16 张不超过 256 种 RGBA 颜色的图片已转换为 `LV_IMG_CF_INDEXED_8BIT`，颜色和 Alpha 与转换前逐像素一致。`face.png`（323 色）和 `setting.png`（371 色）超过 256 色，仍保留 `LV_IMG_CF_TRUE_COLOR_ALPHA`。

`UI/ui.h` 中共声明了 18 张图片，工程已逐一加入 Keil：

```text
temperature, humidity, heartrate, heartbeat, bluetooth, stopwatch,
calendar, environment, health, compass, setting, information,
flag, start, restart, pause, face, pointer
```

以下两个文件仍是旧的 LVGL 9 描述符，但没有任何页面声明或引用它们，因此没有加入 Keil：

```text
UI/images/ui_img_humidity_main_png.c
UI/images/ui_img_temperature_main_png.c
```

不要在未转换的情况下把它们加入 Keil，否则会再次出现 `lv_image_dsc_t`、`LV_COLOR_FORMAT_I8` 等 LVGL 9 类型错误。

**LVGL 显示刷新：** `UserLib/Lvgl/porting/lv_port_disp.c` 支持 16 位和 32 位色深。16 位时直接把 LVGL RGB565 数据按高字节、低字节顺序发送给 LCD；32 位时把 ARGB8888 转换为 RGB565 后发送。当前工程使用 16 位路径。

**触摸：** `UserLib/Lvgl/porting/lv_port_indev.c` 把 CST816 注册为 LVGL 指针设备。触摸坐标使用 CST816 原始 X/Y，LCD 控制器的 20 像素行偏移只由 `lcd.c` 处理，不能重复扣减。

**SquareLine 后续重新导出注意事项：**

1. 保持目标为 LVGL 8.3.11、16 位色深。
2. 覆盖 `UI/` 后确认 `UI/ui.h` 中的 `LV_IMG_DECLARE()` 与图片文件一致。
3. 尽量在 SquareLine 导出时就选择 Indexed 8-bit；如果重新导出为 True Color Alpha，需要重新转换。
4. 默认字体已切换到 `ui_font_Cn16`，工程不再编译或链接 Montserrat 等内置字体。
5. Keil 中只编译实际被 `ui.h` 声明的图片。
6. 重新编译并检查链接结果。

### 1.2 UI 导航与页面

UI 导航已经集中到 `UI/ui_navigation.c/.h`，页面点击和 CST816 手势不再直接散落在 SquareLine 生成代码中。

当前页面：

```text
Home, Setting, Environment, Heartrate, Timer,
Calendar, Bluetooth, Compass, Config, Info
```

页面采用按需创建：首次进入某个页面时调用对应的 `ui_xxx_screen_init()`，之后保留在 LVGL 内存池中。

**点击导航：**

- 首页温度/湿度图标：进入 Environment。
- 首页心率图标：进入 Heartrate。
- 首页右滑或上滑：进入 Setting。
- Setting 列表：点击进入对应功能页。
- Setting 中的“设置”入口：进入 Config。
- Setting 中的“详细信息”入口：进入 Info。

**滑动导航：**

- 首页右滑：进入 Setting。
- 首页上滑：进入 Setting。
- 非首页右滑：返回上一页。
- 下滑：暂不用于页面导航，保留给 Setting 等纵向滚动列表。
- 左滑：暂不使用，保留给后续快捷页面。

导航使用页面历史栈：

```text
Home -> Setting -> Environment
Environment 右滑 -> Setting
```

如果直接从首页进入功能页：

```text
Home -> Environment
Environment 右滑 -> Home
```

### 1.3 任务划分

CST816 已独立为 `Task/Src/task_touch.c`。

**触摸任务职责：**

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

`TaskDisplay` 仍是唯一的 LVGL 所有者。

**显示任务职责：**

- LCD 初始化与背光控制；
- 调用 `lv_timer_handler()`；
- 向 LVGL 提供触摸坐标快照；
- 消费滑动手势；
- 调用 `UiNavigation_HandleGesture()`；
- 后续消费系统数据和传感器数据并更新对应控件。

LVGL 不是线程安全的。后续即使增加独立应用任务，也只能通过队列或任务通知向显示任务发送“页面事件/数据更新事件”，不能直接调用 `lv_*`。

**当前任务配置：**

| 任务 | 优先级 | 栈大小 | 周期 | 说明 |
|---|---:|---:|---:|---|
| TaskTouch | 2 | 512 words | 10 ms 配置值，实际约 12 ms | CST816 采样与手势发布 |
| TaskDisplay | 1 | 2048 words | 5~30 ms | LCD、LVGL、页面导航 |
| Idle | 0 | 128 words | 事件驱动 | 静态分配 |

FreeRTOS 堆已从 10 KB 调整为 24 KB，为触摸任务、队列和后续基础任务预留空间。

**后续任务划分建议：**

| 任务 | 建议优先级 | 建议栈 | 周期 | 职责 |
|---|---:|---:|---:|---|
| TaskSystem | 2 | 512~768 words | 500~1000 ms | RTC 时间、电池/电源状态、系统状态汇总 |
| TaskSensor | 2 | 768~1024 words | 100~1000 ms | AHT21 温湿度、SPL06 气压、LSM303 加速度/磁力计等低速传感器 |
| TaskHealth | 3 | 1024 words 以上 | 事件/固定采样 | EM7028 数据采集、心率算法、运动检测 |
| TaskComm | 2 | 1024 words 左右 | 事件驱动 | KT6368A/串口协议、命令收发、参数同步 |
| TaskStorage | 1 | - | 事件驱动 | EEPROM/Flash 参数、日志、配置版本管理 |

TaskHealth 等心率和运动算法开发时再建立，初期 UI 只显示占位值。

**任务通信原则：**

- 触摸任务 -> 显示任务：单槽触摸状态队列 + 单槽滑动事件队列。
- 系统/传感器任务 -> 显示任务：数据快照或事件队列。
- 显示任务 -> 其他任务：命令队列或任务通知。
- 不在中断中直接更新 LVGL。
- 不在多个任务中同时访问同一个 I2C 总线。
- 后续如果多个传感器共用 I2C，应增加总线互斥或统一到单一传感器任务。

### 1.4 软件 I2C 互斥锁

为软件 I2C 总线增加 FreeRTOS 互斥锁，避免多个硬件/任务并发访问同一总线时事务时序被打断。

- `Soft_I2C_t` 结构体增加 `SemaphoreHandle_t mutex` 字段，每条总线实例持有一把锁；
- `Soft_I2C_Init()` 创建互斥锁（重复初始化时复用，避免句柄泄漏）；
- `Soft_I2C_Send_Bytes()` / `Soft_I2C_Receive_Bytes()` 在事务开始获取锁，统一出口释放锁；
- `FreeRTOSConfig.h` 中 `configUSE_MUTEXES` 由 0 改为 1，启用 mutex 支持。

后续新增传感器等 I2C 从设备时，只要复用 `Soft_I2C_t` 与事务接口，即可自动获得总线互斥保护。

## 二、问题排查记录

### 2.1 右滑返回时连续返回多次

**现象**

在功能页右滑返回上一页时，一次物理滑动有时会连续返回多层。

**根因**

CST816 在滑动过程中会持续上报 `GestureID`（例如 `RIGHTGLIDE = 0x04`）。触摸任务每 10 ms 采样一次，未做门控时会把同一个滑动手势重复写入手势事件队列，显示任务随后重复消费并多次调用 `UiNavigation_Back()`。

**修改**

在 `BSP/Src/touch.c` 中新增 `Touch_FilterGesture()` 门控状态机：

- 一次接触（按下到松手）只发布一次滑动手势；
- 发布滑动手势后把 `s_gesture_armed` 置为 `false`；
- 只有当检测到松手（`finger_count == 0`）并且 `GestureID` 回到 `NOGESTURE` 后，才重新把 `s_gesture_armed` 置为 `true`，允许下一次滑动。

`Touch_GetGesture()` 现在返回的是已经门控后的手势。

### 2.2 右滑返回时容易触发点击手势

**现象**

右滑返回的松手动作有时会被 LVGL 判定为点击，触发按钮或图标的 `LV_EVENT_CLICKED`。

**根因**

LVGL 指针输入设备在按压状态下，松手会进入 `indev_proc_release()` 并发送 `LV_EVENT_CLICKED`。右滑返回时如果按压状态没有及时取消，松手就被 LVGL 当作点击处理。

**修改**

在 `UserLib/Lvgl/porting/lv_port_indev.c` 新增 `lv_port_indev_cancel_press()`，内部调用 `lv_indev_wait_release()`。显示任务在消费到“会切换页面”的手势时，先调用该函数取消当前按压；下一次读到松手时只发送 `LV_EVENT_PRESS_LOST`，不再生成 `LV_EVENT_CLICKED`。

### 2.3 Setting 页上下滑动不顺畅、会触发点击

**现象**

在 Setting 页上下滑动列表时，要么页面无法滚动，要么滚动过程触发按钮点击。

**根因**

- 显示任务此前对任何滑动手势（包括 `UPGLIDE`、`DOWNGLIDE`）都调用 `lv_port_indev_cancel_press()`。
- LVGL 8.3 中，输入设备一旦处于 `wait_until_release` 状态，`indev_proc_press()` 会直接返回，不再执行滚动处理，导致 Setting 页的纵向滚动被打断，按压/释放状态也异常，表现为误点击或滚动不顺畅。
- `LV_INDEV_DEF_READ_PERIOD` 为 30 ms，相对 10 ms 触摸采样偏慢，影响滚动跟手性。

**修改**

1. 在 `UI/ui_navigation.c` 新增 `UiNavigation_GestureChangesPage()`，只判断手势是否真的会触发页面切换：
   - 首页 `UPGLIDE` -> 进入 Setting，返回 `true`；
   - 非首页 `RIGHTGLIDE` -> 返回上一页，返回 `true`；
   - Setting 页中的 `UPGLIDE` / `DOWNGLIDE` 保留给 LVGL 原生滚动，返回 `false`。
2. `Task/Src/task_display.c` 只在 `UiNavigation_GestureChangesPage() == true` 时调用 `lv_port_indev_cancel_press()`，然后统一交给 `UiNavigation_HandleGesture()`。
3. `UserLib/Lvgl/lv_conf.h` 将 `LV_INDEV_DEF_READ_PERIOD` 从 30 ms 调整为 10 ms，匹配 `TASK_TOUCH_PERIOD_MS`，改善滚动跟手性。

### 2.4 Home 图片按钮绕过导航状态机

**现象**

- 从 Home 页点击下方温度、湿度、心率图片按钮进入对应页面后，右滑无法返回 Home；
- 在这些页面内上滑会弹出 Setting 页；
- 只有从 Home 图片按钮进入时才会出现，从 Setting 列表进入则正常。

**根因**

`ui_Home.c` 中三个图片按钮（温度、湿度、心率）的事件回调仍使用 SquareLine 生成的 `_ui_screen_change()` 直接切换屏幕，绕过了 `ui_navigation.c` 的导航状态机：

- `s_current_page` 没有更新，仍为 `UI_PAGE_HOME`；
- 历史栈没有压入 Home。

因此右滑返回时被判定为“Home 页右滑空操作”，上滑时被判定为“Home 页上滑进入 Setting”。

**修改**

把三个图片按钮的回调改为统一走导航接口，并引入 `ui_navigation.h`：

```c
#include "../ui_navigation.h"

// 温度按钮
UiNavigation_GoTo(UI_PAGE_ENVIRONMENT);
// 湿度按钮
UiNavigation_GoTo(UI_PAGE_ENVIRONMENT);
// 心率按钮
UiNavigation_GoTo(UI_PAGE_HEARTRATE);
```

这样会正确更新 `s_current_page` 并压入历史栈，右滑返回和上滑行为恢复正常。

---

## 三、待验证事项

上板需要依次确认：

1. 点击首页温度、湿度、心率图标能进入对应页面；
2. 首页右滑或上滑能进入 Setting；
3. 功能页右滑只返回一层，不连续返回；
4. 右滑返回松手时不触发按钮点击；
5. Home 图片按钮进入的页面右滑能返回 Home，且上滑不再弹 Setting；
6. Setting 列表可以正常上下滚动，不触发页面跳转；
7. 从按钮上开始上下滑动，不触发点击；
8. Setting 列表所有入口都能进入对应页面；
9. 连续切换页面后不花屏、不死机；
10. 触摸任务和显示任务同时运行时没有明显卡顿。
