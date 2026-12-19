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
BSP/           板级驱动：delay、lcd、soft_i2c、sensor_i2c、touch、bl24c02f、mpu6050、aht21、barometer、heartrate、wdog
Task/          FreeRTOS 任务：task_init、task_input、task_display、task_sensor、config.h
UI/            SquareLine 1.6.3 生成页面（不含业务逻辑）+ ui_events 转发
User/          App（页面业务 + 共享服务）+ UI（六个视图文件、ui_navigation）
UserLib/       LVGL 8.3.11、FreeRTOS、eMPL（DMP）
```

**User/Src/UI 的视图拆分**

业务按页面拆成六个文件，每个视图使用自己的 `.c/.h`，调用方只包含需要的视图头：

| 文件 | 职责 |
|---|---|
| `ui_home_view.c` / `ui_home_view.h` | 首页 `Load/Tick`：时间/日期、当天进度条与最新快照温湿度 Arc/标签刷新 |
| `ui_sensor_view.c` / `ui_sensor_view.h` | 环境页 `LoadEnvironmentPage/Tick`：从 `app_sensor` 最新快照渲染温湿度、气压 |
| `ui_clock_view.c` / `ui_clock_view.h` | 时钟页日期编辑器；从滚轮读值并写入 RTC |
| `ui_config_view.c` / `ui_config_view.h` | 设置页回显；设置项写入；离开页面通过 `AppConfig` 登记保存请求 |
| `ui_info_view.c` / `ui_info_view.h` | 详细信息页 `Load/Tick`：系统状态与栈占用百分比 |
| `ui_touchcal_view.c` / `ui_touchcal_view.h` | 触摸校准页进度、完成回调与返回动作 |
| `ui_navigation.c` / `ui_navigation.h` | 页面路由、返回栈、滑动开关判定、页面生命周期状态机（延迟回收/缓存） |

**App 模块对应关系**

- 页面业务：`ui_clock_view.c ↔ app_clock.c`、`ui_config_view.c ↔ app_config.c`、`ui_info_view.c ↔ app_info.c`、`ui_touchcal_view.c ↔ app_touchcal.c`。
- `ui_home_view.c` 与 `ui_sensor_view.c` 保持纯展示职责，由当前 `ACTIVE` 页面的 `on_tick` 分别读取 `app_clock` 和 `app_sensor` 最新快照；UI 视图不包含 `task_*.h`，不直接消费 Task 队列。
- 共享服务：`app_sensor.c`（`AppSensor_Snapshot_t` 合并保存温湿度/气压和独立有效标志，`TaskSensor` 发布、显示任务读取，临界区只保护快照复制）、`app_display.c`（显示电源/熄屏状态机，通过 `AppDisplay_SetStayAwake()` 接收保持亮屏请求）与 `eeprom_record.c`（EEPROM 记录读写与校验工具，App 模块不直接访问 BL24C02F）。

拆分原则：生成文件（`UI/screens/*.c`、`UI/ui_events.c`）只保留控件构建与**一行**业务转发；所有业务逻辑都在 `User/Src/UI/` 下，重新导出 SquareLine 不会丢失功能。检查清单见本文附录 A（SquareLine 再生成检查清单）。

- 显示任务独占 LVGL，所有 `lv_*` 只在显示任务上下文（`TaskDisplay` 及其驱动的页面 `on_tick`）中调用。
- 输入任务统一采样 CST816 等输入源，通过单槽队列把状态和手势交给显示任务。
- MPU6050、AHT21、SPL06-001 和 EM7028 共用一条软件 I2C 总线 `sensor_i2c`，用两层互斥锁保护。

### 1.3 当前构建状态

```text
0 Error(s), 31 Warning(s)
Code=167292 RO-data=233204 RW-data=1308 ZI-data=105764
```

`APP_DEBUG_TASK_STACK_USAGE=1U` 时构建结果为 `Code=168500 RO-data=233272 RW-data=1332 ZI-data=106196`，同为 `0 Error(s), 31 Warning(s)`；最终源码保持 `0U`。当前 31 条警告构成：LVGL 上游 20 条、`heartrate.c` 1 条、`User/Src/UI/ui_navigation.c` 中当前工作区已有的页面表枚举与 `0U` 混用警告 10 条。本次 Active Tick 改造涉及的 Task 和页面视图文件无新增警告。页面生命周期状态机与 3 页缓存回收已启用；Info 页临时 LVGL 堆测量代码已在 Phase 5 清理，Info 页只显示系统状态和任务栈占用。

---

## 二、开发进度

### 2.1 显示与 LVGL

- ST7789 驱动在 `BSP/Src/lcd.c`，坐标统一在驱动内加 20 像素 Y 偏移。
- LVGL 8.3.11，16 位色深，`LV_COLOR_16_SWAP=0`。
- LVGL tick 通过 `LV_TICK_CUSTOM=1` 直接读取 FreeRTOS SysTick（`UserLib/Lvgl/porting/lv_port_tick.h`）；`configTICK_RATE_HZ=1000`，1 tick = 1 ms。`TaskDisplay` 不再手工调用 `lv_tick_inc()`，LVGL 动画、定时器和任务计时共用同一时基。
- lv_port_disp.c 支持 16/32 位色深，当前使用 16 位路径。
- 当前显示链路使用双 10 行绘制缓冲和整区域异步 DMA，详见 2.12。
- SquareLine 导出的页面在 `UI/`；19 张图片中 17 张为 `LV_IMG_CF_INDEXED_8BIT`，`face.png` 和 `setting.png` 保留 `LV_IMG_CF_TRUE_COLOR_ALPHA`。
- 气压计图标 `barometer.png` 为 25×25，原始像素只有 162 种 RGBA 颜色，已无损转换为 8 位索引色（1024 字节 Palette + 625 字节索引）。
- SquareLine 重新导出可能把该图片恢复为 True Color Alpha，并覆盖 `ui.h` 的声明；导出后需重新转换，并确认 `ui_img_barometer_png.c`、`ui.h`、`CMakeLists.txt` 和 `filelist.txt` 均保留。
- 重新导出时保持 LVGL 8.3.11 + 16 位色深，并确认 `ui.h` 的 `LV_IMG_DECLARE()` 与图片文件一致。

### 2.1.1 True Color Alpha 转 Indexed 8-bit

- 转换脚本：`Docs/lvgl_tc_alpha_to_indexed8.py`，只使用 Python 标准库；完整中文说明见本文附录 C（LVGL True Color Alpha 转 Indexed8 指南）。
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

- 转换脚本自带回读校验（`--check` 可只检查不写文件）；转换后用 LVGL 实际渲染确认效果。

### 2.2 UI 导航与页面生命周期

- 导航集中在 `User/Src/UI/ui_navigation.c` / `User/Inc/UI/ui_navigation.h`（旧文档写的 `UI/ui_navigation.c` 已过时），页面点击和手势都走导航接口。
- 当前 11 个页面：Home、Setting、ClockDate、Calendar、Timer、Environment、Heartrate、Compass、Config、Info、TouchCal。
- 页面生命周期状态机（Phase 1 骨架 + Phase 2 回收）：
  - 状态：`UNINIT`（未创建）→ `READY`（已创建可缓存）→ `ACTIVE`（当前显示）→ `LEAVING`（已离开，等待宽限期）→ `DESTROY_PENDING`（等待下一轮 Tick 销毁）→ `UNINIT`；`DESTROY_PENDING` 期间重新进入时复用现有 screen 并取消销毁。
  - 页面表 `s_pages[]` 每项包含 `screen`、`init`、`destroy`、`on_enter`、`on_exit`、`on_tick`、`name`、`flags`；运行时状态单独放在 `s_page_runtime[]`（11 项，ZI 增加 132 B）。
  - `UiNavigation_LoadPage()`：先创建目标页，失败则保持当前页且不压/出栈；旧页立即 `on_exit` 并转 `LEAVING`；`lv_scr_load_anim()` 后更新当前页；最后执行目标页 `on_enter`。
  - 过渡保护 250 ms；`LEAVING` 宽限期 300 ms；`READY` 页面离开满 1000 ms 后才允许淘汰；目标页创建成功后才压栈，`Back()` 成功后才出栈。
  - 回收开关 `UI_NAV_RECYCLING_ENABLE = 1`，缓存策略为 **3 页**：Home（`PINNED`，常驻且不占淘汰额度）+ 当前页 + 1 个非常驻缓存页（`UI_NAV_CACHE_PAGES = 1`）。切页瞬间可能短暂存在 4 页，下一轮 `Tick` 按离开时间最旧淘汰，先标 `DESTROY_PENDING`，下一轮 `Tick` 才真正 `destroy`。
  - `UiNavigation_Tick()` 由 `TaskDisplay` 每轮调用：处理 `LEAVING -> READY`、销毁 `DESTROY_PENDING`、缓存淘汰，然后遍历页面表，只对 `state == UI_PAGE_STATE_ACTIVE` 且 `on_tick != NULL` 的页面调用 `on_tick`。当前状态机保证同一时刻只有一个 ACTIVE 页面；非活动缓存页不执行 tick。
  - `UiNavigation_DestroyPage()` 拒绝销毁当前活动页；`UiNavigation_DestroyAll()` 仅用于关机/重启停止 UI 的场景。生成文件里的 `UI/ui.c::ui_destroy()` 未使用且漏了 ClockDate，不依赖它。
- 页面 hook 与重建回填：

| 页面 | on_enter | on_exit | on_tick | 说明 |
|---|---|---|---|---|
| Home | `UiHomeView_Load()` | — | `UiHomeView_Tick()` | `Load` 重置时间/日期和温湿度缓存并同步最新时钟/快照；`Tick` 刷新时间及 `environment_valid` 的 Home 温湿度 Arc/标签 |
| ClockDate | `UiClockDateView_LoadClockDateEditor()` | — | — | 重建后重新回填 roller |
| Environment | `UiSensorView_LoadEnvironmentPage()` | — | `UiSensorView_Tick()` | `Load` 重置有效缓存并从最新快照立即刷新；`Tick` 按两个有效标志刷新温湿度/气压 Bar 与文本 |
| Config | `UiConfigView_Load()` | `UiConfigView_OnExit()` | — | 进入时从 AppConfig 回显；离开时调用 `AppConfig_RequestSave()` 登记保存请求 |
| Info | `UiInfoView_Load()` | — | `UiInfoView_Tick()` | `Load` 重置“上次显示值”缓存并调用 `Tick`；`Tick` 按变化刷新状态与栈占用 |
| TouchCal | `UiTouchCalView_Load()` | — | — | 进入时配置目标框并重置进度；300 ms 定时器与返回动作在视图内管理 |
| Timer / Heartrate / Compass | 预留 | 预留 | 预留 | 业务未接入，各视图头文件与页面表只保留接口位置注释，不提供空实现 |

- 重建回填要点：`UiHomeView_RepaintTemperatureHumidity()` 是 Home 页 Arc/标签的统一绘制入口，首次有效数据时设置 Arc 范围（Home 页生成代码中的 Arc 默认量程为 0–100）；`UiHomeView_Load()` 重置时间/日期和温湿度缓存并调用 `UiHomeView_Tick()`，从当前时钟与 `app_sensor` 最新快照强制重绘时间与温湿度，供页面重建/重新进入时兜底；`UiSensorView_LoadEnvironmentPage()` 重置有效缓存并调用 `UiSensorView_Tick()` 立即同步最新快照；`UiInfoView_Load()` 重置“上次显示值”缓存并立即刷新。Home 常驻不销毁后不再保存 Home 屏幕指针缓存。`UiNavigation_GoTo()` 返回是否切换成功，供触摸校准入口判断是否真正进入了校准页。
- 导航规则：
  - Home 上滑 / 右滑 -> Setting；
  - 非 Home 右滑 -> 返回上一页；
  - 按压对象为滑块时，本次滑动手势交给控件，不触发页面切换；
  - Setting 列表点击 -> 对应功能页；
  - Setting 中的“设置” -> Config，“详细信息” -> Info。
- 手势导航只有一个入口 `bool UiNavigation_HandleGesture(GestureID_t)`：返回值即“本次手势是否真的切了页”，`TaskDisplay` 据此决定是否调用 `lv_port_indev_cancel_press()`。旧版的 `UiNavigation_GestureChangesPage()`（预判）已删除，避免两处规则不一致。
- 页面表保留 `destroy` 列是必要的：`ui_TouchCal_screen_destroy()` 内部要调用 `UiTouchCalView_Deinit()` 结束校准状态，删掉会导致校准状态永不清理；所有生成页的 `destroy` 必须删除屏幕并把屏幕/子控件全局指针置 NULL，回收后重新 `init` 才安全。
- Home 的三个图片按钮（温度/湿度/心率）必须走 `UiNavigation_GoTo()`，不能直接调用 `_ui_screen_change()`。

### 2.3 任务划分

| 任务 | 优先级 | 栈 | 周期 | 职责 |
|---|---:|---:|---:|---|
| TaskInit | 4 | 2048 words | 启动一次 | 板级硬件初始化、LVGL/UI 初始化与首帧刷新、创建其他任务、删除自身 |
| TaskDisplay | 3 | 2048 words | 5~30 ms | 只跑 LVGL 主循环、页面导航、滑动手势和全局保存请求转发；不消费传感器队列、不直接刷新页面 |
| TaskInput | 2 | 512 words | 10 ms | CST816 等输入源采样、手势门控、发布状态 |
| TaskSensor | 1 | 256 words | 5 分钟 | AHT21 温湿度和 SPL06 气压读取，成功后直接发布合并快照到 `app_sensor` |
| TaskMotion | 1 | 256 words | 20 ms（待定） | MPU6050 FIFO 读取并发布最新值 |
| TaskDatasave | 1 | 256 words | 通知驱动，1 s 兜底 | EEPROM 唯一写入者 |
| Idle | 0 | 128 words | 事件驱动 | 静态分配 |

- **初始化集中到 `TaskInit`**：LVGL、显示移植层、首页、页面路由器、输入设备注册、触摸校准加载全部由启动任务完成。显示任务启动时 UI 已完成首帧刷新，不含任何初始化职责。
  - `TaskInit` 与 `TaskDisplay` 都使用 2048 words：LVGL 首帧整屏绘制和循环刷新是同一深度的调用链（`lv_refr_now` -> 绘制 -> DMA flush），栈需求一致。
  - 因此 `configTOTAL_HEAP_SIZE` 从 24 KB 提升到 32 KB。当前任务栈合计 21.5 KB，TCB/队列/同步对象约 1.8 KB，余量约 8.7 KB。
- **启动顺序中的硬约束**（调整顺序前必须确认）：
  1. `Lcd_Init` -> `lv_port_disp_init`：刷新回调与 DMA 完成信号量由 `Lcd_Init` 建立。
  2. `TouchCal_Load` -> `UiTouchCalView_Start`：后者内部 `TouchCal_Begin()` 会把驱动侧偏移清零，顺序反了会丢掉已保存的校准值。
  3. `TaskInput_Create` -> `lv_port_indev_init`：输入设备的 `read_cb` 依赖输入队列。
  4. `TouchCal_Load` -> `lv_refr_now`：校准偏移必须在首帧前生效。
- **首帧提前到传感器初始化之前**：`lv_refr_now(NULL)` 在 `SensorI2C_Init()` 之前执行，把 MPU6050 的 DMP 固件加载（全流程最慢的一段）挡在用户感知之外。首帧前先调用 `UiHomeView_Tick()` 填入真实时间（此时 `app_sensor` 全为无效，只刷新时间），否则首页会带着 SquareLine 占位文本（`23:59`、`12-30 Turs.`）停留数百毫秒。

- 输入 -> 显示：单槽触摸状态队列 + 单槽手势队列；后续按键事件可继续在输入任务内扩展。
- 温湿度/气压 -> 显示：`TaskSensor` 读取 AHT21 和 SPL06 成功后更新任务局部 `AppSensor_Snapshot_t` 并调用 `AppSensor_Publish()`；`TaskDisplay` 和页面 tick 只通过 `AppSensor_Get()` 读取最新合并快照；传感器不再使用队列。
- `app_sensor` 的临界区只保护整份快照复制；AHT21/SPL06 单路失败时保留该路上次有效值和有效标志，不清除另一路数据。
- AHT21 和 SPL06 周期相同、共用传感器总线，合并为一个 `TaskSensor`；AHT21 的 80~200 ms 测量等待在 5 分钟周期下不影响气压读取。
- 运动传感器 -> 后续动作：单槽 MPU6050 最新值队列，当前只发布数据，尚未接入抬腕/计步动作。
- AHT21 和 MPU6050 使用独立任务及周期，慢速 AHT21 测量不会阻塞高频 MPU6050 读取。
- LVGL 非线程安全，其他任务只能通过队列或任务通知向显示任务发送事件，不能直接调用 `lv_*`。
- `GestureID_t` 定义在 `BSP/Inc/input_types.h`（不包含任何 HAL/RTOS 头）。`ui_navigation.h` 与 `Task/Inc/task_input.h` 只依赖该头；`touch.h` 也不再包含 `main.h`，HAL 只进入真正操作 GPIO 的驱动 `.c` 文件。

### 2.4 软件 I2C 与互斥锁

**两条独立总线：**

| 总线 | 实例 | 引脚 | 使用设备 |
|---|---|---|---|
| 触摸总线 | `s_touch_i2c` | PB4 / PB6 | CST816 |
| 传感器总线 | `s_sensor_i2c`（通过 `SensorI2C_Get()` 访问） | PB13 / PB14 | MPU6050、AHT21 |

**两层锁模型（传感器总线）：**

```text
设备事务锁（BspLock_t s_mpu_lock / s_aht21_lock / s_spl06_lock …）
        ↓ 先获取
总线锁（s_sensor_i2c.mutex，由 soft_i2c 内部持有）
        ↓ 后获取
```

- `s_sensor_i2c.mutex`：soft_i2c 在单次 I2C 事务内获取，AHT21、SPL06、MPU6050 共用。
- 设备事务锁统一由 `BSP/Inc/bsp_lock.h` 提供，不再每个驱动各写一份 `Xxx_CreateMutex/Xxx_Lock/Xxx_Unlock`：
  - `BspLock_Ensure()`：调度器运行时才建锁，可重复调用，已存在则直接返回就绪；
  - `BspLock_Take()` / `BspLock_Give()`：未就绪或等待超过 `BSP_LOCK_TIMEOUT_MS`（500 ms）时 Take 返回 false，调用方据此提前返回错误；最长合法持锁是 AHT21 的 80~200 ms，500 ms 留有余量；
  - `BspLock_IsReady()`：查询句柄是否可用。
- 使用方：`aht21`、`barometer`、`mpu6050`、`touch`、`bl24c02f`、`lcd`。
- 锁顺序固定为“设备锁 -> 总线锁”，禁止反向获取，避免死锁。
- 公共总线实例位于 `BSP/Src/sensor_i2c.c`，不再定义在通用 `soft_i2c.c` 中；`TaskInit` 调用一次 `SensorI2C_Init()`。
- 触摸总线独立使用 `s_touch_lock -> s_touch_i2c.mutex`，不会与传感器总线互相阻塞。
- `soft_i2c` 在总线锁不存在或获取失败时直接返回错误，禁止无锁事务。
- 设备锁 `BspLock_Take()` 和总线锁 `Soft_I2C_Lock()` 的等待上限都是 500 ms；超时返回错误，避免某个任务卡死后其他任务永久等待。最长合法持锁是 AHT21 的 80~200 ms。
- `soft_i2c`、`SensorI2C_Init()` 和各传感器驱动的状态型接口统一返回 `Sensor_Status_t`，总线层与设备层使用同一套错误码。
- soft_i2c 还提供总线恢复（9 个时钟脉冲释放 SDA）和 SCL 时钟拉伸超时。

**头文件依赖原则**

- `soft_i2c.h` 直接包含 `stm32f4xx_hal.h`（只为 `GPIO_TypeDef`），**不**包含 `main.h`。`main.h` 是 CubeMX 的总汇头，会把全部外设句柄拖进每个 I2C 驱动。
- `delay.h` 只包含 `<stdint.h>`；`DWT`/HAL 只由 `delay.c` 内部使用。早期版本让 `delay.h` 包含 HAL，导致所有 include `soft_i2c.h` 的文件被动依赖 HAL 实现细节。
- `touch.h`、`wdog.h` 不包含任何 HAL 头；需要 GPIO 宏的 `.c` 自己包含 `main.h`。
- `app_info.c` 为了换算栈占用百分比，只读取 `Task/Inc/config.h` 的 `TASK_*_STACK_WORDS`，不调用任何 Task 层函数；这是有意保留的只读配置依赖。

### 2.5 MPU6050 与 DMP

- 文件：`BSP/Src/mpu6050.c/.h` + `UserLib/eMPL/`（`inv_mpu`、`inv_mpu_dmp_motion_driver`）。
- 初始化流程：WHO_AM_I -> `mpu_init` -> 传感器/FIFO/采样率 -> 加载 DMP 固件 -> 方向矩阵 -> 使能特性 -> 使能 DMP -> 自检 -> 42 Hz LPF。
- 自检只用于写入零偏：某个轴自检不通过（常见于启动时设备被移动或克隆芯片）不会阻止 DMP 启动，本次不写 bias，由 `DMP_FEATURE_GYRO_CAL` 在静止后自动校准；原始位图保存在 `g_mpu_self_test_result` 供调试器查看（0xFF 表示未运行到自检）。只有自检采样阶段的 I2C 错误才会让初始化失败。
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
- 全程由设备事务锁保护，避免多任务并发打乱测量状态或数据。
- 失败路径约定：锁创建或获取失败时立即返回 `SENSOR_ERR_MUTEX`，**不得**在无锁状态下继续访问总线；`AHT_ReadData()` 的“未初始化 / 空指针”检查放在取锁之前，避免释放未持有的锁。
- 对外接口统一返回 `Sensor_Status_t`，调用方使用 `SENSOR_OK` 判断成功。

### 2.7 系统状态显示

- `User/Src/App/app_info.c` + `User/Inc/App/app_info.h` 保存最近一次错误码（并同时提供任务栈占用统计）；完整使用指南见本文附录 B（系统状态显示使用指南）。
- 任意普通任务可调用 `AppStatus_Report(code)` 上报错误码，`code` 为 0 时表示恢复正常。
- 状态存储在单个 `volatile uint32_t` 中。Cortex-M4 上对齐 32 位读写是原子的，因此不需要临界区；上报方只赋值，显示任务只读取。
- 状态显示在“设置 -> 详细信息”页面底部：绿色“系统状态:正常”或红色“系统状态:故障 E<code>”。
- 上报函数不操作 LVGL；页面状态机在 Info 页处于 `ACTIVE` 时通过 `on_tick` 调用 `UiInfoView_Tick()`，由它填充 `ui_Info` 页的 `ui_StatusLabel` 和 `ui_SystemLabel`。
- Info 页的 `ui_StatusLabel` / `ui_SystemLabel` 是生成文件中的占位标签，由 `ui_info_view.c` 在运行时填充；重新导出时必须保留这两个控件和可垂直滚动的 `ui_Panel3`。
- **只在失败路径上报**：成功路径不再写状态码（2026-12-08 清理）。早期版本在 AHT21 初始化成功、任务创建成功、每轮读取成功时也上报，导致首页长期停留 `E41`/`E43` 红点并持续重绘；该临时轨迹已删除。
- **错误码用枚举定义**：码值集中在 `User/Inc/App/app_info.h` 的 `AppStatus_Code_t`，调用点不再写裸数字。固定码 1–8（其中 2、4 随传感器队列移除而废弃为空号）；区间基址 30/50/70/80/100，前四段各 10 个值，MPU 段为 100–129。

**栈占用百分比与栈溢出检测**

- `configUSE_TRACE_FACILITY=1`；`User/Src/App/app_info.c` 通过 `uxTaskGetSystemState()` 读取 Display/Input/Sensor/Motion/Datasave 的 `usStackHighWaterMark`，换算成“已用栈 / 配置栈大小”的百分比，每秒缓存一次。
- Info 页底部 `ui_SystemLabel` 第一行显示 `总占用:xx%`，后面是 5 个任务各自的占用百分比；任务未创建或统计不到时显示 `--`。
- 总占用 = 实际统计到的任务已用栈之和 / 这些任务栈大小之和 × 100%，不是各任务百分比的简单相加；任务缺失时只统计实际存在的任务。
- **可选调试功能**：任务栈占用统计与 Info 页显示由 `User/Inc/App/app_info.h` 的 `APP_DEBUG_TASK_STACK_USAGE` 控制，当前工程设为 `0U`（关闭），调试时改为 `1U` 启用。启用时 `AppTaskStats_*` 与 `ui_info_view.c` 的栈占用文本参与编译，需要 `configUSE_TRACE_FACILITY = 1`；设为 `0U` 时 `AppTaskStats_*` 声明、实现和静态缓存被条件编译剔除，`ui_info_view.c` 隐藏 `ui_SystemLabel`，Info 页只显示系统状态。
- 当前只测量，不自动调整 `config.h` 里的栈大小。
- `configCHECK_FOR_STACK_OVERFLOW=2`：上下文切换时检查栈末端填充。溢出时 `vApplicationStackOverflowHook()` 把任务名写入 `g_stack_overflow_task`、检测点写入 `g_stack_overflow_detect_file/line`，然后进入 `Error_Handler()`。
- FreeRTOS 只能在上下文切换时发现溢出，无法还原最初的溢出调用点；`configASSERT` 失败的真实文件/行记录在 `g_assert_file` / `g_assert_line`，用调试器查看。

| 错误码 | 枚举名 | 含义 |
|---|---|---|
| 1 | `APP_STATUS_SENSOR_I2C_INIT` | SensorI2C 初始化失败 |
| 3 | `APP_STATUS_SENSOR_TASK` | 传感器任务创建失败（AHT21/气压共用） |
| 7 / 8 | `APP_STATUS_MOTION_QUEUE` / `APP_STATUS_MOTION_TASK` | 运动任务队列 / 任务创建失败 |
| 30+`rc` | `APP_STATUS_AHT_READ_BASE` | AHT21 读取返回通用错误（见下方码表） |
| 50+`rc` | `APP_STATUS_AHT_INIT_BASE` | AHT21 初始化返回通用错误 |
| 70+`rc` | `APP_STATUS_BARO_READ_BASE` | 气压读取返回通用错误 |
| 80+`rc` | `APP_STATUS_BARO_INIT_BASE` | 气压初始化返回通用错误 |
| 100+`rc` | `APP_STATUS_MPU_INIT_BASE` | MPU6050 初始化返回具体阶段（通用错误或 `MPU_ERR_*`） |

`rc` 即 `Sensor_Status_t`：1=设备锁、2=I2C、3=ID、4=未就绪、5=未初始化、6=参数、7=CRC、8=超时；MPU 初始化还可能返回 `MPU_ErrorCode_t` 的 16~25（MPU 私有阶段）。例如 AHT21 读取 CRC 失败上报 `37`（30+7），初始化时 I2C 失败上报 `52`（50+2）；MPU 加载 DMP 固件失败上报 `120`（100+20），自检采样 I2C 错误上报 `102`（100+2）。

- 正常运行（无传感器故障）时 Info 页显示绿色“系统状态:正常”。故障码会一直保留，直到下一次故障覆盖或调 `AppStatus_Report(0)` 清除。

### 2.8 SPL06-001 气压传感器

- 驱动文件：`BSP/Src/barometer.c`、`BSP/Inc/barometer.h`；原空壳 `air_pressure.h` 已删除。
- I2C 地址为 `0x76`，与主控板原理图中 SDO 经 10 kΩ 下拉到 GND 的配置一致。
- 当前配置：压力和温度均为 4 Hz，压力 64 倍过采样、温度单次过采样，模式为连续测量压力和温度。
- 压力过采样大于 8 倍，初始化时写入 `CFG_REG = 0x04`（`P_SHIFT=1`）；温度使用单次过采样，因此不打开 `T_SHIFT`。
- 初始化会轮询 `COEF_RDY + SENSOR_RDY`，读取并解析 18 字节校准系数；其中 c0/c1 为 12 位有符号数，c00/c10 为 20 位有符号数。
- 读取时要求 `PRS_RDY + TMP_RDY` 同时置位，并将 24 位原始数据按有符号数处理。
- 驱动输出 `pressure_comp` 的单位为 Pa；`ui_sensor_view` 在刷新界面前除以 100 转换为 hPa。
- 初始化接口为 `SPL06_Init()`；业务读取接口为 `SPL06_Read(&data)`，一次设备锁内完成就绪检查、原始值读取、补偿和结果拷贝，输出压力单位为 Pa、温度单位为摄氏度。
- 错误码遵循统一约定：`1=设备锁`、`2=I2C`、`3=产品 ID`、`4=数据未就绪`、`5=未初始化`、`6=参数错误`、`7=CRC`、`8=超时`。
- 主机侧测试覆盖产品 ID、校准系数位域、`P_SHIFT`、测量配置、状态位、I2C 错误、24 位符号扩展、压力/温度补偿和统一读取接口。
- 当前已接入 `TaskInit`（`SPL06_Init()` -> `TASK_SENSOR_BAROMETER_READY`）、`TaskSensor`（5 分钟周期）和 UI（环境页气压 Bar 与文本）。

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
- 驱动对外接口：`HeartRate_Init()`、`HeartRate_Start()`、`HeartRate_Stop()`、`HeartRate_GetMode()`、`HeartRate_ReadData()`、`HeartRate_LedEnabled()` 和 `HeartRate_SoftReset()`；设备操作由 `BspLock_t` 设备锁串行化，I2C 总线锁仍由 `soft_i2c` 管理。该模块当前全部符号都不可达（链接器已丢弃），属于后续接入心率功能时再启用的预留实现。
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

- 校准逻辑在 `User/Src/App/app_touchcal.c` 与 `User/Inc/App/app_touchcal.h`；驱动 `BSP/Src/touch.c` 只保留偏移的应用，通过 `Touch_SetCalOffset()` 接收上层推入的值，避免 BSP 反向依赖应用层。
- `TaskInit()` 调用 `BL24C02F_Init()`，EEPROM 初始化失败时不阻塞启动，校准模块使用零偏移兜底。
- `TaskDisplay()` 在初始化 LVGL 后调用 `TouchCal_Load()`；无有效记录时自动进入校准页面。
- `UI/screens/ui_TouchCal.c` 只负责控件构建/销毁和单行事件转发；`User/Src/UI/ui_touchcal_view.c` 统一管理目标框尺寸、进度文本、点击坐标处理、完成后的 300 ms 返回定时器和返回动作。
- `UI/screens/ui_Config.c` 增加“触摸校准”按钮，用于已校准设备重新校准。
- 校准期间 `TaskDisplay()` 忽略滑动手势导航，防止校准点击被识别为页面切换。
- 原计划的无定时器/右滑取消改造（Phase 3：5/5 后手动右滑返回、1~4 点右滑取消）已取消，当前仍保留完成后约 300 ms 自动返回、校准期间禁止右滑的流程；`ui_TouchCal_screen_destroy()` 在页面被回收时调用 `UiTouchCalView_Deinit()` 清理定时器和校准状态。

**校准流程：**

1. `UiTouchCalView_Start()` 调用 `TouchCal_Begin()` 清空内存累加状态并临时清零驱动偏移（不擦除 EEPROM 中的旧记录）；随后 `UiNavigation_GoTo(UI_PAGE_TOUCH_CALIBRATION)` 返回是否真正切入校准页，失败时立即 `TouchCal_End()`。
2. 校准期间 `Touch_Read()` 返回 CST816 原始坐标，不做偏移转换；正常模式下才应用已保存偏移。
3. 整个校准屏幕接收 `LV_EVENT_CLICKED`，`UiTouchCalView_OnClick()` 通过 `lv_indev_get_act()` 和 `lv_indev_get_point()` 获取点击坐标。
4. `TouchCal_AddPoint()` 接收屏幕坐标，只接受目标框内的点（同时拦截负坐标与越界坐标）。目标框中心为屏幕中心 `(120,140)`，半宽/半高为 48 px，即 X 范围 `72..168`、Y 范围 `92..188`；目标框像素尺寸由视图进入页面时按同一常量设置。
5. 框外点击不累加，进度保持不变。
6. 第 5 次有效点击后计算 5 次原始坐标的整数平均值，并求：

```text
offset_x = 120 - average_raw_x
offset_y = 140 - average_raw_y
```

7. 偏移限制为 `-60..60`。超限时清空本次累计并回到 `0/5`。
8. 有效结果先更新 RAM 和驱动偏移并置待写标志，由后台保存任务写入 EEPROM 并回读校验；完成约 300 ms 后调用 `TouchCal_End()` 并返回上一页面。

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

双缓冲、整区域一次异步 DMA、字节序转换和 flush_ready 时序都用临时主机测试验证过，验证后测试代码已随 `tmp/` 删除。上板回归按 4.4 清单执行。

### 2.13 设置页与屏幕超时

**实现状态：**代码已实现并通过 Keil 构建；上板行为按第四节清单验证。

**设置页业务：**

- SquareLine 导出的设置页只有「屏幕常亮」开关带一个错误回调：`ui_event_AlwaysOnSwitch` 把 `ui_WristWakeSwitch` 的 `LV_OBJ_FLAG_CLICKABLE` 标志取反，点一次后开关就点不动，属于错误绑定，已替换为真实业务回调。
- 控件现在各自绑定真实回调：`ui_BrightnessSlider`（亮度）、`ui_AutolockDropdown`（亮屏时间）、`ui_WristWakeSwitch`（抬腕亮屏）、`ui_AlwaysOnSwitch`（屏幕常亮）、`ui_TouchCalButton`（触摸校准，调用 `UiTouchCalView_Start()`）。
- 业务实现统一放在 `User/Src/UI/ui_config_view.c`，`UI/screens/ui_Config.c` 只保留从 LVGL 控件读值的薄包装函数，保持与 SquareLine 生成代码一致的风格。
- 每个视图使用独立的 `.c/.h` 头文件，头文件不引入 LVGL，对外只暴露按值传参的接口，调用方只包含自己使用的视图头，避免所有包含者被动依赖其他页面。

**存储策略：**

- 设置值通过 `AppConfig` 缓存在 RAM，离开设置页时统一写入 EEPROM，详见 2.15。
- 所有修改都必须走 `AppConfig_Set*` 接口，它在一次调用内完成“夹紧到合法范围 + 改值 + 置脏”；同值不置脏，避免无谓的 EEPROM 写入。`AppConfig_Get()` 返回副本，不再允许直接写字段。
- `ui_config_view.c` 的 setter 只调用 `AppConfig_Set*`，不直接访问 EEPROM。

**默认值与范围：**

| 项目 | 默认值 | 范围 |
|---|---|---|
| 屏幕亮度 | 100% | 10–100%（0% 只由熄屏内部使用） |
| 亮屏时间 | 15 s（下拉索引 2） | 5 / 10 / 15 / 30 / 60 s |
| 屏幕常亮 | 关 | 开 / 关 |
| 抬腕亮屏 | 关 | 开 / 关（本轮仅保存状态） |

亮度下限设为 10% 是因为 0% 与熄屏在视觉上无法区分，用户调到 0% 后会误以为设备死机。

**屏幕超时状态机（`AppDisplay_Tick()`）：**

- 实现位于 `User/Src/App/app_display.c`，显示任务直接调用 `AppDisplay_Tick()`；UI 层不再转发电源状态机。计时用 FreeRTOS tick（`xTaskGetTickCount()`），不依赖 LVGL。
- 每轮显示循环调用一次；`TaskDisplay` 只负责调用，不保存计时状态。
- 无触摸且未开启「屏幕常亮」时，超过当前档位时间调用 `Lcd_SetBacklightPercent(0)` 熄屏。
- 熄屏只关背光：不关 LCD 显示电源、不调用 `Touch_Sleep()`，因此触摸控制器始终可唤醒。
- 熄屏期间任意触摸按下 → 立即恢复配置亮度，并通过 `lv_port_indev_cancel_press()` 让这次按压不产生 `LV_EVENT_CLICKED`。
- 唤醒接触期间的手势全部丢弃（包括松手帧才上报的滑动），避免「右滑唤醒顺带退回上一页」。实现上用连续松手采样解除拦截（计数 `< 2` 时递增，因此实际第 3 次松手才解除），因为 CST816 的滑动手势可能在松手那一帧才上报。
- 触摸校准期间（`TouchCal_IsActive()` 为真）重置计时并不熄屏，防止校准到一半黑屏。
- 熄屏状态下打开「屏幕常亮」会通过 `AppDisplay_Wake()` 立即点亮屏幕，否则用户会以为开关无效。
- 背光写入的唯一所有者是 `app_display`：UI 层调用 `AppDisplay_SetBrightness()`，不再直接调 `Lcd_SetBacklightPercent()`。

**尚未接入：**

- 抬腕亮屏只在 RAM 中保存开关值，等 `TaskMotion` 的抬腕判定完成后接入。
- 唤醒源目前只有触摸；按键与抬腕唤醒随各自功能一起补。

### 2.14 时钟页日期设置

**实现状态：**代码已实现并通过 Keil 构建；日期校验逻辑已用 Python 对照 `datetime` 全量验证。

**页面结构（2026-12-06 重排）：**

时钟页包含时间与日期两个编辑区，外加确认按钮。

- 时间行：时、分、秒三个滚轮，冒号放在列间空隙并对齐滚轮垂直中心。
- 日期行：年、月、日三个滚轮。**星期滚轮已删除**，因为 `WeekDay` 由日期反推即可，不需要用户选择。
- 三列等宽布局：左右留白 10/11 px，列间距 12 px，列宽 65 px，所有控件都在 240×280 屏幕内。
- 垂直分三段：时间行（y=25..105）、日期行（标题 111、单位 128、滚轮 145..225）、确认按钮（y=233..265），段间留 6-8 px，底部留白 15 px。
- `ui_Panel2` 的 `pad_all` 显式设为 0，避免默认主题内边距让绝对坐标偏移；同时关闭面板滚动。
- 滚轮和标签的尺寸/位置/样式在 `ui_ClockDate_screen_init()` 里逐控件平铺设置（SquareLine 导出风格，未抽公共 helper）。

**日期写入 RTC：**

- 全部 RTC 访问集中在 `User/Src/App/app_clock.c`：`AppClockDate_Get()` 读时间+日期并校验字段合法性后计算星期，`AppClockDate_Set()` 校验时间/日期后再写 RTC。`UI/ui_events.c` 与各视图文件不再包含 `rtc.h` 或调用 `HAL_RTC_*`。
- `AppClockDate_Set()` 先校验输入，再写时间、写日期；输入非法时不产生任何 RTC 写入。年份换算为 `RTC_DateTypeDef.Year = 完整年份 - 2000`。
- `WeekDay` 是 RTC 的必填字段，页面不向用户暴露星期选择，由 `AppClockDate_WeekDay()` 用 Sakamoto 算法从年月日反推，保证与日期自洽。`AppClockDate_Set()` 忽略调用方传入的星期，一律重新推算；`AppClockDate_Get()` 也按日期重新计算，不信任 RTC 寄存器中的星期值。
- 任何一步失败（时间非法、日期非法、`SetTime`/`SetDate` 失败）都会把确认按钮置红，成功置绿。使用颜色而非文字反馈，因为 `ui_font_Cn16`/`Cn32` 未包含「已保存/失败/无效」等字形，直接显示会出现空白方块。

**闰年与月份天数校验：**

- `AppClockDate_IsLeapYear()`（`app_clock.c` 内静态函数）：能被 400 整除，或能被 4 整除且不能被 100 整除。
- `AppClockDate_DaysInMonth()`（静态函数）：返回 1–12 月的天数，2 月按闰年返回 28 或 29。
- `AppClockDate_DateIsValid()`（静态函数）：限定年份 2000–2099，校验月份 1–12、日不为 0 且不超过当月天数；`AppClockDate_TimeIsValid()` 校验 24 小时制时间。
- `ui_clock_view.c` 只根据 `AppClockDate_Get()` / `AppClockDate_Set()` 的返回值回填或置色，不再单独调用校验函数；日期滚轮读值与写入 RTC 由 `UiClockDateView_ConfirmFromRollers()` 承担，生成文件只做事件转发。

验证结果：2026-02-29 拒绝、2024-02-29 通过、2000-02-29 通过、2100-02-29 拒绝、2026-04-31 拒绝；Sakamoto 星期推算与 Python `datetime.isoweekday()` 在 2000–2026 全部日期上零误差。迁移到 `app_clock` 后已用主机测试穷举验证：1996–2104 全部年月天数、1999–2101 全部日期合法性、2000–2099 全部日期星期，与迁移前实现逐值一致。

**天数滚轮：固定选项，不重建**

- 日期滚轮选项固定为 `01`–`31`，与 SquareLine 导出的原始设置一致，运行期不调用 `lv_roller_set_options()`。
- 闰年**不影响滚轮选项**：2 月仍然显示 01–31，用户可以选到 29/30/31 日。
- 手动设置日期时，`UiClockDateView_ConfirmFromRollers()` 把滚轮快照交给 `AppClockDate_Set()`；后者拦截非法日期，例如 2026-02-29、2026-04-31 都会被拒绝，确认按钮变红，RTC 不变。
- 自然运行时（用户不手动改日期）由 RTC 自己在月份切换时维护正确天数。首页日期直接读 RTC 的 `Date` 字段显示，闰年 2 月 29 日能正常显示。
- `UiClockDateView_LoadClockDateEditor()` 直接使用 `AppClockDate_Get()` 已校验的小时、分钟、秒、月、日；年滚轮只覆盖 2026–2030，年份越界时钳位避免无符号减法下溢，不重建滚轮选项。

**为什么不在滚轮上禁用非法日期**

SquareLine 的滚轮是静态字符串，运行期重建会覆盖导出的原始设置，并引入选中项重置、选项闪烁等副作用。改成固定选项 + 保存时校验，页面结构与导出结果保持一致，行为也更可预测。代价是用户能在 2 月选中 30 日，只有在点确认时才被拒绝。

**已知限制：**

- 年滚轮仅 26–30（对应 2026–2030），按 SquareLine 示例保留。RTC 年份超出该范围时，`UiClockDateView_LoadClockDateEditor()` 会钳到最近端点，避免无符号减法下溢；此时保存会把年份写成钳位后的值。

**SquareLine 重新生成后的修复项：**

- `ui_DayRoller` 的导出选项在 `31` 之后多出 `06 07 08 09 10 11 12` 共 7 个错误项，已删除；这会导致按索引定位选中日时取到错误日期。
- 重新生成会覆盖 `ui_Config.c` 的手工回调。每次导出后都需要检查 `ui_event_BrightnessSlider / AutolockDropdown / WristWakeSwitch / AlwaysOnSwitch / TouchCalButton`、对应事件注册以及 `ui_AlwaysOnSwitch` 的 `LV_EVENT_VALUE_CHANGED` 绑定是否仍在。


### 2.15 设置持久化（EEPROM 单页槽）

**实现状态：**代码已实现并通过 Keil 构建，记录格式已用脚本验证。

**EEPROM 分区表**

`BL24C02F` 共 256 字节、16 字节一页。记录按页存放，各自带魔数与 CRC，加载时按魔数识别归属，互不干扰。分区表与记录工具统一在 **`User/Inc/App/eeprom_record.h`**，各模块只引用其中的宏：

```text
0x00 - 0x0F  触摸校准记录   app_touchcal.c    魔术 "TCAL"
0x10 - 0x1F  显示设置记录   app_config.c 魔术 "CONFIG"
0x20 - 0x2F  预留：运动参数
0x30 - 0x3F  预留：闹钟 / 日程
0x40 - 0xFF  预留
```

新增一组配置时占用下一个空闲页即可，既有地址永久不变，不需要迁移数据。这就是最小可用的「目录」；真正的 TOC（变长记录表）留到需要存日程表或步数历史时再做。

**公共记录工具**

`User/Src/App/eeprom_record.c` 提供 CRC16（poly 0x1021、init 0xFFFF、不反射）、记录头匹配、CRC 校验与写入（CRC 位于偏移处并覆盖其前全部字节）、16 位小端读写，以及 **`Eeprom_ReadRecord()` / `Eeprom_WriteRecordVerified()`**（唯一读取/写入入口，写入后回读比对）。触摸校准与显示设置共用同一套实现，避免各抄一份；公共工具要求调用方传入 16 字节记录缓冲和合法参数，不再重复做长度/空指针兜底，记录内容合法性由各模块的解析函数负责。

**记录格式的统一约定**

- 布局：`[魔数][版本][负载...][CRC16][尾部保留]`，CRC 覆盖从记录起点到 CRC 字段之前。
- 触摸校准：魔数 "TCAL"、版本 1、CRC 位于 `[12..13]`、覆盖 `[0,12)`。
- 显示设置：魔数 "CONFIG"、版本 1、CRC 位于 `[14..15]`、覆盖 `[0,14)`。
- 触摸校准记录的 `[14..15]` 是**不受 CRC 保护的尾部保留字节**，每次写入恒为 0 且无人读取。这是既有格式约定，改动会让已烧录设备的记录失效，因此保持不变。



### 2.16 触摸校准迁移到 User/App

**背景**

原先校准状态机、EEPROM 记录、目标框判定、偏移计算全部写在 `BSP/Src/touch.c` 里，占该文件约 300 行（总 508 行）。这些属于应用逻辑而非芯片驱动。

**迁移内容**

- 新建 `User/Src/App/app_touchcal.c` + `User/Inc/App/app_touchcal.h`，承接全部校准逻辑与 EEPROM 记录。
- `BSP/Src/touch.c` 只保留两个 `int16_t` 偏移和一个 `Touch_ApplyOffset()`，通过新增的 `Touch_SetCalOffset()` 接收上层推入的值。依赖方向变为 `app_touchcal.o → touch.o` 单向，BSP 不再反向依赖应用层。
- 原先 `Touch_Read()` 里的 `if (active) 返回原始坐标` 分支被删除：进入校准时业务层直接把偏移置 0，驱动自然返回原始坐标，热路径少一个判断。
- 接口改名：`Touch_Cal*` → `TouchCal_*`，调用点同步更新（`task_display.c`、`ui_touchcal_view.c`、`ui_navigation.c`）。

**顺带修复：进入校准不再擦除旧记录**

原实现 `TouchCal_Begin()` 第一件事就是擦除 EEPROM 里的校准记录。因此用户点开「触摸校准」后如果中途右滑返回或断电，旧参数已经丢失，下次启动会被迫重新校准。

新实现只在集满 5 点、计算成功且写入回读一致后才覆盖记录。中途退出时 `TouchCal_End()` 恢复原有偏移，旧校准继续有效。若写入失败，会回滚到保存前的值，保证「本次运行」与「重启后」行为一致。

**记录格式保持不变**

校准记录仍是 `[0..3]TCAL [4]版本 [6..7]x [8..9]y [12..13]CRC`，CRC 覆盖前 12 字节。已用脚本逐字节比对全部偏移组合，与旧实现完全一致，已烧录设备的校准不会失效。

---

### 2.17 后台数据保存任务（EEPROM 唯一写入者）

**实现状态：** 已实现并通过 68 项主机测试与 Keil 构建（2026-12-08，未提交）。

**背景**

`Task/Src/task_datasave.c` 原来只是一个空 `for(;;)`，`TaskDatasave_Create()` 没有任何调用者。而 EEPROM 的两条写入通路都在显示任务里同步执行：

| 数据 | 触发点 | 原实现 |
|---|---|---|
| 显示设置 | 离开 Config 页 | `AppConfig_Flush()`：写一页 + 5 ms 写周期 + 回读比对 |
| 触摸校准 | 第 5 次点击 | `TouchCal_SaveRecord()`：同上 |

结果是切页动画开始前先有一次 I2C 写阻塞，且写入逻辑分散在两个模块里，将来新增记录还要再抄一遍写+回读+校验。

**职责划分**

- 后台任务 `TaskDatasave` 是 EEPROM 的**唯一写入者**。
- 持久化模块只维护内存状态与"待写"标志，提供幂等的 `bool Xxx_Flush(void)`：干净时立即返回 `true`，不产生任何 I2C 事务。
- 所有持久化记录统一经 `eeprom_record.c` 的 `Eeprom_ReadRecord()` / `Eeprom_WriteRecordVerified()` 访问 BL24C02F；`app_config` 与 `app_touchcal` 的公开头文件不再传递 EEPROM 记录布局或驱动头文件。
- 数据变化处只置内存脏标志；需要尽快落盘时由**显示任务**调用 `TaskDatasave_Request()`，它发一次任务通知，不做 I/O。
  - UI 层不直接依赖任务层：离开 Config 页时由页面表的 `on_exit` 调用 `UiConfigView_OnExit()`，后者调用 `AppConfig_RequestSave()` 登记保存请求；`TaskDisplay` 每轮调用 `AppConfig_TakeSaveRequest()` 取走标志后再通知后台任务。

```c
/* Task/Src/task_datasave.c */
static const TaskDatasave_FlushFn_t s_flush_items[] =
{
    AppConfig_Flush,
    TouchCal_Flush,
};
```

新增持久化数据只需三步：模块提供 `Flush()`、表里追加一项、变化处调用 `Request()`。

**保存语义（方案 A：弱一致）**

写入失败时数据保持"待写"标志，已生效的值不回滚：

- 设置：内存值仍生效，下一次退出设置页或兜底轮询时重试。
- 校准：新偏移**立即推给驱动并生效**，写入失败只影响下次开机是否保留，"没存进去"不等于"校准失败"。

代价是掉电可能丢失最近一次未落盘的修改；收益是显示任务不再被 I2C 写周期阻塞，且故障时用户仍能使用正确校准。

**竞态修复：写入期间的修改不能被误清**

原 `AppConfig_Flush()` 在写+回读成功后无条件清脏标志。由于 `BL24C02F_Program()` 内部有 `vTaskDelay(5 ms)`，写入期间其他任务完全可能修改配置——这些修改会被这次写入错误地标记为"已保存"，永久丢失。

现在引入单调递增的修改序号：

```c
static uint32_t s_settings_dirty_seq;

void AppConfig_MarkDirty(void)
{
    s_settings_dirty = true;
    s_settings_dirty_seq++;
}

/* Flush 内 */
seq_before = s_settings_dirty_seq;
/* ... 写入与回读比对 ... */
if (s_settings_dirty_seq == seq_before)   /* 期间无人改动才清账 */
{
    s_settings_dirty = false;
}
```

主机测试 `Test_FlushKeepsDirtyWhenChangedDuringWrite` 在 EEPROM 写入回调里修改亮度，验证脏标志被保留、新值不被旧值覆盖、下一次落盘能写入新值。

**雪崩保护**

- 写入失败后进入 1000 ms 退避窗口，期间不重试，避免 I2C 或 EEPROM 持续异常时反复擦写。
- 空闲时任务每 1000 ms 醒一次检查内存标志作为兜底，防止某处遗漏 `Request()` 导致数据永不落盘；这一次唤醒不产生 I2C 事务。

**启动时的默认值落盘**

空白 EEPROM 首次启动时 `AppConfig_Load()` 回落默认值并置脏，但此时还没有任何用户操作，没人会调用 `Request()`。因此 `TaskDatasave_Create()` 在创建任务后主动请求一次，保证默认记录能写进去。

`TaskDatasave_Create()` 必须在 `TaskDisplay_Create()` 之前调用：`TaskDisplay` 每轮会把 `AppConfig_TakeSaveRequest()` 取到的请求转成 `TaskDatasave_Request()`，若保存任务尚未创建，通知会被静默丢弃。

**调用链（Keil map 实测）**

```text
task_init.o(i.TaskInit)                 refers to task_datasave.o(i.TaskDatasave_Create)
task_display.o(i.TaskDisplay)           refers to task_datasave.o(i.TaskDatasave_Request)
ui_navigation.o(i.UiNavigation_LoadPage) 只置标志，不引用 task_datasave.o
task_datasave.o(.constdata)             refers to app_config.o(i.AppConfig_Flush)
task_datasave.o(.constdata)             refers to app_touchcal.o(i.TouchCal_Flush)
app_touchcal.o(i.TouchCal_Flush)           refers to app_touchcal.o(i.TouchCal_SaveRecord)
```

`AppConfig_Flush` 与 `TouchCal_Flush` 的唯一引用者都是后台任务的函数表，显示任务路径上已不存在 EEPROM 写操作。UI 导航层与任务层之间也不再存在直接引用。

**记录格式未变**

设置记录仍是 `[0..5]CONFIG [6]版本 [7]负载长度 [8]flags [9]亮度 [10]时间索引 [11..13]保留 [14..15]CRC`，校准记录仍是 `[0..3]TCAL [4]版本 [6..7]x [8..9]y [12..13]CRC`。已烧录设备的记录可以继续使用。

**主机测试（已按约定清理）**

本轮验证用的 9 套主机测试（gcc + 内存 EEPROM / 脚本 I2C / LVGL 录制桩，共 234 项检查）放在 `tmp/host/`，**验证通过后已随 `tmp/` 一起删除**，不留在仓库里。当时的结果：

```text
app_config:          all 16 checks passed
app_config_setters:  all 33 checks passed
app_touchcal:             all 29 checks passed
task_datasave:         all 28 checks passed
aht21:                 all 19 checks passed
bl24c02f:              all 44 checks passed
bsp_lock:              all 16 checks passed
ui_navigation:         all 29 checks passed
ui_view_environment:   all 20 checks passed
```

覆盖的场景包括：无修改不写、写入失败保留脏标志、回读不一致保留脏标志、写入期间修改不被误清、多次修改合并为一次写入、校准中途退出不写、集满 5 点不阻塞、重复 Flush 不重复写、写入失败不回滚偏移、退避窗口、漏发通知的兜底；AHT 锁创建/获取失败时不访问总线且不释放未持有的锁；EEPROM 跨页拆分与失败路径释放设备锁；`bsp_lock` 在调度器未启动时不建锁、重复 Ensure 只建一次；页面导航手势规则与返回栈；环境页刷新只在数值变化时写控件、进入页面强制重设 range。

因此 `TouchCal_GetOffset` 与 `UiNavigation_GetCurrentPage` 这两个仅测试使用的只读访问器，也在清理测试时一并从固件中删除。

### 2.18 页面管理与 LVGL 堆测量

- LVGL 内存池 `LV_MEM_SIZE = 48 KB = 49152 B`；页面由 `User/Src/UI/ui_navigation.c` 状态机管理，启用 3 页缓存（Home 常驻 + 当前页 + 上一页）。
- 测量使用 Info 页临时输出与 `UiInfoView_MemTrack()` 后台 250 ms 采样 `free_size`（峰值已用 = `49152 - min_free`）；临时测量接口、标签文本和 `TaskInit`/`TaskDisplay` 中的临时调用均已在 Phase 5 删除。
- 注意：LVGL 8.3.11 的 `lv_mem_monitor_t.max_used` 不可信——`lv_mem_alloc()` 累加请求大小，`lv_mem_free()` 减去含头部的 TLSF 块大小，`lv_mem_realloc()` 完全不更新 `cur_used/max_used`（label 文本、obj 样式表、children 数组都走 realloc）。只使用 `free_size` / `used_pct` / `frag_pct`。

| 场景 | free_size | 实际已用 | 占比 | frag |
|---|---|---|---|---|
| 开机只有 Home | 42004 B | 7148 B | 14.5% | — |
| Phase 0：全部 11 页常驻 | 15992 B | 33160 B | 67.5% | 8% |
| Phase 2：启用 3 页缓存（访问全部页面并反复切换后） | 34916 B | 当前 14236 B；峰值 21408 B | 当前约 29%；峰值 43.5% | 10%（连续切换 100 次不单调递增） |

- Phase 2 峰值比全部页面常驻下降 11752 B（约 35.4%），最大连续空闲块约 31 KB，与其他 10 页平均约 2601 B/页的基线一起确认 3 页缓存满足目标。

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

- 亮度控件 `ui_BrightnessSlider` 是横向滑块（`UI/screens/ui_Config.c`），向右拖动是唯一的调高操作。
- CST816 在固件层面把“手指向右划”识别为 `RIGHTGLIDE (0x04)`，并不会因为落在滑块上而改变判定。
- `Touch_FilterGesture()` 每次接触只发布一次滑动手势，`TaskDisplay` 收到后调用 `UiNavigation_GestureChangesPage(RIGHTGLIDE)`；非 Home 页面恒返回 `true`，于是执行 `UiNavigation_Back()`。
- 因此“水平拖动数值控件”和“右滑返回”在纯手势层面无法区分，必须在分发手势前判断按压对象。

**修改**

1. `UserLib/Lvgl/porting/lv_port_indev.c` 新增 `lv_port_indev_slider_drag_active()`：读取指针输入设备的 `act_obj`，用 `lv_obj_check_type()` 判断按压对象是否为 `lv_slider_class`。
2. `Task/Src/task_display.c` 在消费到滑动手势后先查询该接口：按压对象是滑块时把本次手势丢弃，不再进入导航判断，也不再 `lv_port_indev_cancel_press()`。

判定不依赖 `lv_slider_is_dragged()`。手势往往在“滑动被判定”的同一采样帧内上报，而 `dragging` 标志由 LVGL 的 `LV_EVENT_PRESSED` 设置、受事件时序影响；用“按下对象是滑块”作为依据在滑动的第一帧就成立，不会漏判。

这样滑块正常响应拖动全程，松手也不会因为 `wait_until_release` 被吞掉；其他页面或非滑块区域的右滑返回逻辑完全不变。判定范围仅限 `lv_slider_class`，`arc`、`dropdown`、`roller`、`switch` 等控件不受影响。

### 3.5 设置页关闭「屏幕常亮」后立刻黑屏

**现象**

打开「屏幕常亮」使用一段时间（远超亮屏时间档位）后关闭该开关，屏幕在下一轮显示循环立刻变黑，看起来像死机。

**根因**

`SetAlwaysOn(false)` 只清除了 `always_on` 标志，没有刷新"最近活动时间"。此时 `now - s_last_activity` 早已超过超时时间，`AppDisplay_Tick()` 的熄屏判断在同一轮就成立。

**修改**

关闭「屏幕常亮」时重置最近活动时间为当前时间，重新开始计时。这与常见设备的交互一致：改动亮屏相关设置后重新计满一个完整周期。

### 3.6 熄屏期间拖动亮度会让状态机与背光脱节

**现象**

熄屏状态下（例如通过 `AppDisplay_SetBrightness` 被外部调用）修改亮度，背光会亮起，但 `s_screen_on` 仍为 `false`。此后触摸会被当作「唤醒」，重复执行一次点亮。

**根因**

`SetBrightness()` 无条件调用 `Lcd_SetBacklightPercent()`，没有检查 `s_screen_on`。

**修改**

熄屏期间只记录亮度值，不写背光；`s_screen_on` 为真时才立即应用。唤醒时统一由 `AppDisplay_Tick()` 用最新记录的亮度点亮，保证 `app_display` 是背光的唯一写入者。

### 3.7 环境页每次气压更新都会重设温湿度 bar 的 range

**现象**

气压每 5 分钟更新一次，但每次都会连带调用 `lv_bar_set_range()` / `lv_bar_set_start_value()` 设置温度与湿度 bar，即使这两个值根本没变。

**根因**

原实现用 `if ((parts & UI_SENSOR_REPAINT_ALL) != 0U)` 判断"是否重设 range"。由于 `REPAINT_ALL = TEMP_HUM | BAROMETER`，任何非零 `parts` 与它按位与都非零，于是气压单独更新（`parts == REPAINT_BAROMETER`）也会走进温湿度的 range 设置分支。

**修改**

改为 `if (parts == 0U)`：`parts` 为 0 专指"进入页面、只重设 range"，其余情况只刷新 `parts` 指定区域的数值。语义更贴近调用方的实际意图，也消除了多余的 4 次 LVGL 调用/次气压更新。

**验证**

主机测试对 `set_range` / `set_start_value` / `set_value` 的调用次数做了精确断言：进入页面时温湿度 2 次、两者都有效时 3 次；气压单独更新时 `set_value` 恰为 1 次、`set_range` 恰为 0 次。

### 3.8 生成文件中的时钟业务会在重新导出时静默丢失

**现象**

`UI/ui_events.c` 曾被标为 SquareLine 生成文件，但里面写了 65 行 RTC 读取、闰年校验与 `HAL_RTC_SetTime/SetDate`。一旦重新导出，整个时钟设置功能消失，编译器不会报错（`ConfirmClockDate` 仍在头文件声明）。

**根因**

事件回调的业务实现直接写在生成文件里，没有独立存放位置。

**修改**

`ConfirmClockDate()` 收缩为一行转发，业务迁到 `User/Src/UI/ui_clock_view.c` 的 `UiClockDateView_ConfirmFromRollers()`。生成文件里只剩控件构建与调用。

**防回归**

新增 SquareLine 再生成检查清单（现并入本文附录 A），逐条列出所有生成文件中的手工内容与导出后必须核对的计数。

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

### 4.5 设置页与屏幕超时

1. 进入设置页，亮度滑块显示 100%，右侧标签显示 `100%`；
2. 拖到 10% 立即变暗、拖到 100% 立即变亮，标签同步；
3. 亮屏时间选 5 s，返回首页静置 5 秒后熄屏；
4. 熄屏时点屏幕 → 立即恢复亮度，且这次点击不触发任何控件；
5. 熄屏时右滑 → 只亮屏，不返回上一页；
6. 亮屏时间选 15 s，打开「屏幕常亮」→ 静置 60 秒不熄屏；关闭后 15 秒熄屏；
7. 熄屏状态下打开「屏幕常亮」→ 立即点亮；
8. 「抬腕亮屏」开关可拨动并保持显示，无其他效果；
9. 退出设置页再进入，四个控件保持刚才的值；
10. 进入触摸校准页面后静置超过超时时间，屏幕不熄灭；
11. 拖动亮度滑块全程不触发返回（对应 3.4 的回归项）。

### 4.6 时钟页日期设置

1. 进入时钟页，时/分/秒与年/月/日滚轮都显示当前 RTC 时间与日期；
2. 页面无星期滚轮；三列滚轮左右对称，均不贴近屏幕边缘；
3. 日期滚轮始终显示 01–31，拨动月份或年份时选项不变；
3. 把月份拨到 2 月，日期滚轮仍可选 29/30/31；
4. 在 2 月选 30 日点确认 → 按钮变红，RTC 日期不变；
5. 在平年 2 月选 29 日点确认 → 按钮变红；
6. 在闰年（2024/2028）2 月选 29 日点确认 → 按钮变绿，日期写入成功；
7. 在 4 月选 31 日点确认 → 按钮变红；
8. 设置合法日期与时间后点确认 → 按钮变绿，返回首页日期与时间同步更新；
9. RTC 自然运行跨月时（不手动设置），首页日期显示正确；闰年 2 月 29 日能正常显示；
10. 断电重启后日期与时间保持（RTC 带备份电池时）；
11. 反复进出时钟页，滚轮每次都正确回显当前 RTC 值，不残留上次编辑。


### 4.7 设置持久化

1. 进设置页把亮度调到 20%、亮屏时间改成 30s，右滑返回；
2. 再次进入设置页，滑块与下拉框仍是刚才的值；
3. 断电重启后，亮度与亮屏时间仍保持，不再回默认；
4. 关机前把亮度设为 10%，重启后背光直接是 10%，不出现先亮后暗的跳变；
5. 首次烧录（EEPROM 全 0）时启动正常，使用默认值，进入设置页离开后写入记录；
6. 反复进出设置页 5 次但不改任何值，EEPROM 不应有额外写入（可用逻辑分析仪或写周期统计确认）；
7. 打开「屏幕常亮」后离开设置页，重启后该开关仍为开；
8. 触摸校准记录不受影响：先完成一次校准，再修改设置并重启，偏移仍生效。

### 4.8 触摸校准迁移回归

1. 首次启动无记录时自动进入校准页，显示 `0/5`；
2. 点击目标框 5 次完成校准，返回后触摸坐标正确偏移；
3. 进入校准页后立即右滑返回，**旧校准仍然有效**（这是本次修复的重点，旧实现会丢失）；
4. 断电重启后校准仍生效；
5. 校准中途断电，重启后旧校准仍有效；
6. 反复进出校准页不改变已有偏移；
7. 正常使用中触摸坐标无漂移、无卡顿（验证驱动侧偏移注入路径）。

---

### 4.9 后台保存任务回归

1. **首次烧录正常启动**：EEPROM 全 `0xFF` 时开机不卡死，首页正常显示，默认亮度生效。
2. **默认值自动落盘**：首次开机后断电重启，亮度/亮屏时间回到上次的默认配置而非重复初始化（可用读 EEPROM 工具确认 `0x10` 页出现 `CONFIG` 记录）。
3. **设置写入不阻塞切页**：进入设置页调整亮度和亮屏时间，右滑返回首页——动画应立即开始，无明显停顿。
4. **设置断电保持**：改完设置返回后断电重启，亮度/亮屏时间/常亮开关保持修改后的值。
5. **反复进出设置页不产生额外写入**：不改任何控件，反复进出设置页 10 次，用逻辑分析仪或写入计数确认 EEPROM 无写事务。
6. **校准完成不卡顿**：第 5 次点击中心点后，`5/5` 立即显示并正常返回，点击瞬间无约 10 ms 的僵直。
7. **校准断电保持**：完成校准后断电重启，触摸偏移仍然正确。
8. **校准写入失败不回滚**：拔掉 EEPROM（或注入 I2C 故障）完成校准，本次使用中触摸偏移仍正确；恢复 EEPROM 后下次开机仍为旧值（预期行为，方案 A）。
9. **写入失败可自恢复**：拔掉 EEPROM 修改设置并返回，界面无异常；插回后等待约 1 秒或再次进出设置页，配置重新落盘。
10. **系统状态可见**：若持久化长期失败，详细信息页系统状态行应显示对应错误码（当前由各模块自行上报，若后续接入需补错误码）。

---

### 4.10 页面生命周期与缓存回归

1. 11 个页面分别进入、右滑返回、重复进入，显示正常；Home 上滑进 Setting。
2. 连续切换多页后返回较早且已被回收重建的页面，确认回填正确：Home 时间/日期/温湿度 Arc、ClockDate roller、Environment 数值与 Bar、Config 开关/滑块/下拉框、Info 状态与栈占用。
3. 快速返回（离开不足 1 s）应命中缓存不重建；离开超过 1 s 被淘汰后再进入应走重建且数据正确。
4. 切页动画期间连续滑动不崩溃、不重复加载（250 ms 过渡保护）。
5. 每个页面熄屏再唤醒后数据仍正确。
6. 连续切换页面 100 次无崩溃，LVGL 堆 `frag` 不持续单调递增。
7. 若临时重新加入 LVGL 堆测量，峰值已用应低于“全部页面常驻”的 33160 B（68%）基线；不要使用 `lv_mem_monitor_t.max_used`。

---

## 五、后续计划

1. **TaskSensor**：周期读取 AHT21/SPL06，读取成功后直接发布合并快照到 `app_sensor`（已实现）；后续可扩展更多传感器。
2. **TaskMotion**：周期读取 MPU6050，判断抬腕 / 静止 / 运动状态，驱动屏幕亮灭。
3. **手腕运动状态**：用 pitch 角 + 加速度判断抬腕，用陀螺角速度模长判断运动/静止。
4. **RTC 时间显示**：主页时间与日期。
5. **电池与电源状态**：电压采集、电量估算、低电量提示。
6. **蓝牙 / 心率算法**：后期按需接入。
7. **触摸校准增强**：当前已实现单区域 5 次平均的固定偏移校准；后续如边缘误差明显，可评估多点仿射校准。
8. **设置持久化**：设置页当前只存 RAM，后续需要重新规划 EEPROM 配置区（触摸校准占用 `0x00–0x0F`），并考虑写入时机与擦写寿命。
9. **抬腕唤醒**：待 `TaskMotion` 完成抬腕判定后，把事件接入 `UiConfigView` 的唤醒路径，受「抬腕亮屏」开关控制。
10. **Timer / Heartrate / Compass 页面操作**：业务实际接入时，在对应 view 文件实现 `UiTimerView_Load/Tick`、`UiHeartrateView_Start/Stop/Tick`、`UiCompassView_Start/Stop/Tick`，并绑定到 `ui_navigation.c` 页面表预留的 `on_enter/on_exit/on_tick`；页面回调只发起操作请求，不直接创建/删除共享任务。

> 运动功能接入时，建议新增独立任务，不要直接在 `TaskDisplay` 中读传感器；数据可继续通过队列或应用层快照提供给页面 tick，保持 LVGL 单线程访问。

---

## 附录 A：SquareLine 再生成检查清单

SquareLine Studio 1.6.3 导出会**覆盖** `UI/` 下所有生成文件，包括其中手工加入的调用。
每次重新导出后，按本清单逐项核对，确认下列手工内容仍然存在。

判断依据：`git diff UI/` 应当只出现「SquareLine 自身的改动」，不应出现「手工调用被删除」。

---

### 1. 必须恢复的 include 与调用

#### `UI/screens/ui_Home.c`

```c
#include "ui_navigation.h"          // 第 7 行附近
```

三个图片按钮的回调必须调用导航：

| 控件 | 目标页 |
|---|---|
| `ui_TemperatureImgButton` | `UI_PAGE_ENVIRONMENT` |
| `ui_HumidityImgButton` | `UI_PAGE_ENVIRONMENT` |
| `ui_HeartrateImgButton` | `UI_PAGE_HEARTRATE` |

#### `UI/screens/ui_Setting.c`

```c
#include "ui_navigation.h"
```

8 个菜单项各自调用 `UiNavigation_GoTo()`：

| 控件 | 目标页 |
|---|---|
| ClockDate | `UI_PAGE_CLOCK_DATE` |
| Timer | `UI_PAGE_TIMER` |
| Calendar | `UI_PAGE_CALENDAR` |
| Environment | `UI_PAGE_ENVIRONMENT` |
| Heartrate | `UI_PAGE_HEARTRATE` |
| Compass | `UI_PAGE_COMPASS` |
| Config | `UI_PAGE_CONFIG` |
| Info | `UI_PAGE_INFO` |

> 注意：不要写回 `#include "../User//Inc/UI/ui_navigation.h"`。旧版本使用这个双斜杠相对路径，
> 从 `UI/screens/` 出发实际解析不到，只靠 IncludePath 中的 `..` 条目侥幸命中。
> 现已统一为 `#include "ui_navigation.h"`。

#### `UI/screens/ui_Config.c`

```c
#include "ui_config_view.h"
#include "ui_touchcal_view.h"
```

5 个业务回调必须保留并注册到对应事件：

| 回调 | 控件 / 事件 | 调用 |
|---|---|---|
| `ui_event_BrightnessSlider` | `ui_BrightnessSlider` / `LV_EVENT_VALUE_CHANGED` | `UiConfigView_SetBrightness((uint8_t)lv_slider_get_value(...))` |
| `ui_event_AutolockDropdown` | `ui_AutolockDropdown` / `LV_EVENT_VALUE_CHANGED` | `UiConfigView_SetTimeoutIndex((uint8_t)lv_dropdown_get_selected(...))` |
| `ui_event_WristWakeSwitch` | `ui_WristWakeSwitch` / `LV_EVENT_VALUE_CHANGED` | `UiConfigView_SetWristWake(lv_obj_has_state(..., LV_STATE_CHECKED))` |
| `ui_event_AlwaysOnSwitch` | `ui_AlwaysOnSwitch` / `LV_EVENT_VALUE_CHANGED` | `UiConfigView_SetAlwaysOn(lv_obj_has_state(..., LV_STATE_CHECKED))` |
| `ui_event_TouchCalButton` | `ui_TouchCalButton` / `LV_EVENT_CLICKED` | `(void)UiTouchCalView_Start();` |

> SquareLine 导出可能给 `ui_AlwaysOnSwitch` 生成错误的 `LV_EVENT_CLICKED` 回调（切换 `ui_WristWakeSwitch` 的 clickable 标志）；导出后必须替换为上面的 `UiConfigView_SetAlwaysOn` 回调，并确保注册事件为 `LV_EVENT_VALUE_CHANGED`。另需确认 `ui_BrightnessSlider` 范围为 10–100、`ui_BrightnessLabel` 初始文本为 `"屏幕亮度:--%"`。
> 重新导出若恢复成旧聚合头 `ui_view.h`，必须改回 `ui_config_view.h` + `ui_touchcal_view.h`。

#### `UI/screens/ui_ClockDate.c`

这个页面不需要额外 include；`ui_event_ConfirmButton` 的 `LV_EVENT_CLICKED` 分支必须调用 `ConfirmClockDate(e)`，由 `UI/ui_events.c` 转发到 `User/Src/UI/ui_clock_view.c`。重新导出后请确认回调名未被恢复成旧名，并检查 `ui_DayRoller` 选项（见第 2 节）。

#### `UI/ui_events.c`

文件包含：

```c
#include "ui_clock_view.h"
```

`ConfirmClockDate()` 必须保留转发（只有一行）：

```c
void ConfirmClockDate(lv_event_t *e)
{
    (void)e;
    UiClockDateView_ConfirmFromRollers();
}
```

> 历史教训：早期版本把 65 行 RTC 读写直接写在 `ui_events.c` 里，一旦重新导出，
> 整个时钟设置功能会静默失效。现已迁出。

#### `UI/screens/ui_TouchCal.c`

这个页面是**手工维护**的，不属于标准导出结果。整文件都要检查：

- 头文件只包含 `ui_TouchCal.h`、`ui.h`、`ui_touchcal_view.h`；不要再包含 `app_touchcal.h`、`ui_navigation.h` 或已删除的 `ui_view.h`
- 页面文件不再包含返回定时器、进度回调、坐标校验或目标框尺寸计算；这些内容都在 `User/Src/UI/ui_touchcal_view.c`
- `ui_event_TouchCalClicked()` 在 `LV_EVENT_CLICKED` 时只调用 `UiTouchCalView_OnClick()`
- `ui_TouchCal_screen_init()` 开头保留 `if (ui_TouchCal != NULL) return;` 重入保护，末尾不注册任何回调
- `ui_TouchCal_screen_destroy()` 先调用 `UiTouchCalView_Deinit()`，再删除屏幕并把所有全局指针置 `NULL`
- 页面表的 TouchCal 项 `on_enter` 必须是 `UiTouchCalView_Load()`（在 `User/Src/UI/ui_navigation.c`）

> 页面回收启用后，`ui_TouchCal_screen_destroy()` 会在页面离开 1 s 后被调用，必须保证
> `UiTouchCalView_Deinit()`（内部删除返回定时器并结束校准）和所有全局指针置 NULL 都存在，否则会悬挂指针或残留校准状态。

#### `UI/screens/ui_Info.c`

这个页面在生成结果上手工增加了两个运行时填充的占位控件，重新导出后必须保留：

- `ui_Panel3`：240×280，垂直滚动；
- `ui_StatusLabel`（y=200）：`ui_info_view.c` 填 `系统状态:正常/故障 E##`；
- `ui_SystemLabel`（y=230）：`ui_info_view.c` 每秒填 5 个任务的栈占用百分比（第一行总占用）。

`ui_info_view.c` 找不到 `ui_StatusLabel` / `ui_SystemLabel` 时会直接跳过更新，页面只剩静态信息。
不要再改成“运行时动态创建标签”，否则会和占位标签重叠。

---

### 1.1 页面生命周期相关约定

页面路由、返回栈、3 页缓存回收和所有 `on_enter/on_exit/on_tick` hook 都在 `User/Src/UI/ui_navigation.c` 中，由 SquareLine 重新导出不会覆盖。但生成文件必须满足以下约定，否则回收后重新 `init` 会出问题：

- 11 个页面的 `ui_<Page>_screen_init()` / `ui_<Page>_screen_destroy()` 名称不能改；`ui_navigation.c` 的 `s_pages[]` 直接引用它们。
- 每个 `ui_<Page>_screen_destroy()` 必须 `lv_obj_del(ui_<Page>)` 并把该页所有屏幕/子控件全局指针置 `NULL`（部分页面还应在 `screen_init` 开头保留 `if (ui_<Page> != NULL) return;`）。
- 页面业务逻辑仍放在 `User/Src/UI/ui_*_view.c`；`ui_StatusLabel` / `ui_SystemLabel` 只作为 Info 页占位标签，不要在生成文件里加入 LVGL 堆调试文本。
- `UI/ui.c::ui_destroy()` 是生成函数且漏了 `ui_ClockDate_screen_destroy()`，当前未使用；关闭/重启路径应使用 `UiNavigation_DestroyAll()`，不要依赖 `ui_destroy()`。
- 页面表 `s_pages[]` 中 Timer/Heartrate/Compass 的 hook 位置为预留注释，实际接入时在 view 层实现再绑定，不需要改生成文件。

---

### 2. 需要修正的导出缺陷

#### `ui_DayRoller` 选项

导出后可能多出 `06 07 08 09 10 11 12` 等错误项（在 `31` 之后）。
这会让「按索引定位选中日」取到错误日期。请删除多余项，保持 `01`–`31`。

#### 字体与图片

- `ui.h` 中的 `LV_IMG_DECLARE()` 必须与实际存在的 `UI/images/*.c` 一致。
- 重新导出可能把 `indexed8` 图片还原成 True Color Alpha，导致 flash 显著增大。
  转换见 `Docs/OV-Watch_Development_Notes.md` 的 2.1 节。

#### `ui_img_bluetooth_png.c`

工程中没有页面使用它，链接器会自动剔除。若导出新增了对它的引用，需一并检查。

---

### 3. 导出后必做的检查

```powershell
# 1. 手工调用是否还在
Select-String -Path UI/screens/*.c,UI/ui_events.c -Pattern 'UiNavigation_GoTo|UiConfigView_|UiTouchCalView_|UiClockDateView_'

# 2. 是否混入了坏的相对路径
Select-String -Path UI/screens/*.c,UI/*.c -Pattern '\.\./User'
# 期望：无输出

# 3. Keil 工程是否仍包含全部 UI 源文件
Select-String -Path MDK-ARM/Project3_OVWatch.uvprojx -Pattern 'User\\Src\\UI'

# 4. Info 页的状态/栈占用占位控件是否还在
Select-String -Path UI/screens/ui_Info.c -Pattern 'ui_StatusLabel|ui_SystemLabel|ui_Panel3'

# 5. 页面表的 init/destroy 引用是否都能在生成文件中找到
Select-String -Path User/Src/UI/ui_navigation.c -Pattern 'ui_.*_screen_(init|destroy)'
```

期望计数（2026-12 现状）：

| 文件 | 手工调用处数 |
|---|---:|
| `ui_Home.c` | 3 |
| `ui_Setting.c` | 8 |
| `ui_Config.c` | 5 |
| `ui_ClockDate.c` | 0（业务已迁到 `ui_clock_view.c`） |
| `ui_TouchCal.c` | 2 |
| `ui_Info.c` | 0（`ui_StatusLabel`/`ui_SystemLabel` 为手工占位标签，非函数调用） |
| `ui_events.c` | 1 |

---

### 4. 编译验证

```powershell
cmd /c "D:\Keil5\UV4\UV4.exe -r MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build.log" 2>&1 | Out-Null
Select-String -Path 'MDK-ARM/Project3_OVWatch/Project3_OVWatch.build_log.htm' -Pattern 'Error\(s\)|Program Size'
```

要求：`0 Error(s)`，且项目自有文件（`BSP/`、`Task/`、`User/`、`UI/`）没有新增警告。

---

## 附录 B：系统状态显示使用指南

> 适用工程：OV-Watch（STM32F411 + FreeRTOS + LVGL 8.3）
>
> 相关文件：`User/Inc/App/app_info.h`、`User/Src/App/app_info.c`、
> `User/Src/UI/ui_info_view.c`

### 1. 功能说明

`app_info` 中的状态部分保存最近一次错误码，Info（详细信息）页把它显示为“系统状态”行：

- 无错误：绿色 `系统状态:正常`；
- 有错误：红色 `系统状态:故障 E<code>`，例如 `故障 E35`；
- 上报函数可以在任意普通任务中调用；
- 只有显示任务可以执行 LVGL 绘制，避免跨任务访问 LVGL；
- 只保留最后一次错误码，不保存历史记录；
- Info 页底部在开启调试开关时显示 5 个任务的栈占用百分比，第一行是总占用。

Info 页的 `ui_StatusLabel` / `ui_SystemLabel` 是 `UI/screens/ui_Info.c` 里的占位标签，
由 `ui_info_view.c` 在运行时填充；重新导出 SquareLine 时必须保留这两个控件和可垂直滚动的 `ui_Panel3`。

### 2. 文件与工程配置

| 文件 | 作用 |
|---|---|
| `User/Inc/App/app_info.h` | 错误码枚举、任务栈占用百分比结构体与对外接口 |
| `User/Src/App/app_info.c` | 单字状态存储（无锁）；`uxTaskGetSystemState()` 读取、百分比换算与 1 秒缓存 |
| `User/Inc/UI/ui_info_view.h` | `UiInfoView_Load()` / `UiInfoView_Tick()` 声明 |
| `User/Src/UI/ui_info_view.c` | Info 页状态行与栈占用百分比填充 |
| `UI/screens/ui_Info.c` | 生成文件中的状态/栈占用占位标签 |
| `Task/Src/task_display.c` | 调用 `UiNavigation_Tick()`；Info 页处于 ACTIVE 时由页面状态机通过 `on_tick` 调度 `UiInfoView_Tick()` |

Keil 工程配置：

- `app_info.c` 位于 `Application/User/App` 分组；
- `ui_info_view.c` 位于 `Application/User/App` 分组（与其它视图文件一起）；
- 头文件搜索路径包含 `User/Inc/App` 和 `User/Inc/UI`；
- `FreeRTOSConfig.h` 中 `configUSE_TRACE_FACILITY = 1`（栈占用百分比显示的前提）。

业务代码直接包含：

```c
#include "app_info.h"
```

#### 2.1 调试开关：任务栈占用可视化

任务栈占用统计与 Info 页显示是可选调试功能，开关在 `User/Inc/App/app_info.h`：

```c
#define APP_DEBUG_TASK_STACK_USAGE 0U  /* 0=关闭；调试时改为 1U 启用 */
```

- `1U`（调试开启）：编译 `AppTaskStats_GetStackUsage()` 与 `ui_info_view.c` 的栈占用文本，Info 页显示 `total usage / Display / Input / Sensor / Motion / Datasave`，需要 `configUSE_TRACE_FACILITY = 1`。
- `0U`（当前工程配置）：`AppTaskStats_*` 的类型、实现和静态缓存全部不编译，`ui_info_view.c` 隐藏生成的 `ui_SystemLabel` 占位标签，Info 页只显示“系统状态”；不再调用 `uxTaskGetSystemState()`。

修改开关后需要完整重新编译；当前工程 `FreeRTOSConfig.h` 的 `configUSE_TRACE_FACILITY` 保持为 1，即使关闭调试开关也不影响功能（仅不再使用该统计）。

### 3. 对外接口

| 接口 | 调用上下文 | 说明 |
|---|---|---|
| `AppStatus_Report(uint32_t code)` | 任意普通任务 | 写入错误码；`0` 表示恢复正常 |
| `AppStatus_Get(void)` | 显示任务 | 读取当前错误码 |
| `AppTaskStats_GetStackUsage(AppTaskStats_t *out)` | 显示任务 | 开启 `APP_DEBUG_TASK_STACK_USAGE` 时可用；读取 6 个栈占用百分比（总 + 5 任务） |
| `UiInfoView_Tick(void)` | 仅显示任务 | 填充 Info 页状态行和栈占用百分比 |

#### 3.1 上报错误码

```c
#include "app_info.h"

if (SensorI2C_Init() == false)
{
    AppStatus_Report(APP_STATUS_SENSOR_I2C_INIT);
}
```

带返回值的情况使用区间基址加 `Sensor_Status_t`：

```c
AppStatus_Report((uint32_t)APP_STATUS_AHT_READ_BASE + (uint32_t)read_result);
```

`code` 为 `0` 表示恢复正常：

```c
AppStatus_Report(0U);
```

`AppStatus_Report()` 只做一次赋值，不操作 LVGL，可以在任意普通任务中调用。
多次连续上报时，后面的错误码会覆盖前面的错误码，只保留最新值。

#### 3.2 在显示任务中刷新

`UiInfoView_Tick()` 只能在显示任务中调用，并由页面状态机在 Info 页处于 `ACTIVE` 时通过页面表的 `on_tick` 调度：

```c
/* 页面表中 Info 页的绑定 */
{&ui_Info, ui_Info_screen_init, ui_Info_screen_destroy,
 UiInfoView_Load, NULL, UiInfoView_Tick, "Info", 0U}
```

`TaskDisplay` 每轮调用 `UiNavigation_Tick()`；状态机完成状态迁移、销毁和缓存淘汰后，遍历所有 `ACTIVE` 页面并执行其 `on_tick`。缓存中的非活动 Info 页不会刷新。`UiInfoView_Load()` 重置缓存后也会立即调用一次 `UiInfoView_Tick()`。

首次进入 Info 页后才会填充占位标签。在此之前上报的错误码会保留，
进入页面后的下一轮刷新会显示出来。页面回收后 `ui_Info` 变成新对象时，
`ui_info_view.c` 通过指针比较重置缓存并重新填充。

#### 3.3 栈占用百分比

开启 `APP_DEBUG_TASK_STACK_USAGE`（调试时设为 `1U`）时，`UiInfoView_Tick()` 还会调用 `AppTaskStats_GetStackUsage()`，把 6 个百分比写入 `ui_SystemLabel`：

```text
总占用:21%
Display:17%
Input:16%
Sensor:30%
Motion:26%
Datasave:53%
```

每个任务 = (配置栈大小 - `usStackHighWaterMark`) / 配置栈大小 × 100%；
总占用 = 实际统计到的任务已用栈之和 / 这些任务栈大小之和 × 100%，不是各任务百分比的简单相加；任务缺失时只统计实际存在的任务。
任务未创建或统计不到时显示 `--`。
`AppTaskStats_GetStackUsage()` 内部最多每秒调用一次 `uxTaskGetSystemState()`，其余时间返回缓存。
前提是 `FreeRTOSConfig.h` 中 `configUSE_TRACE_FACILITY = 1`。关闭调试开关后不调用该接口，`ui_SystemLabel` 会被隐藏。

### 4. 使用约束

1. `AppStatus_Report()` 可以在其它任务中调用，但不要在中断服务函数中调用。
2. 不要在其他任务中直接调用 `lv_*`，也不要调用 `UiInfoView_Tick()`。
3. 只保留最后一次错误码；后上报的覆盖先上报的。
4. 状态只显示在 Info 页，首页不再显示诊断标记。
5. 故障码会一直保留，直到下一次故障覆盖或调用 `AppStatus_Report(0U)` 清除。
6. 新增传感器或阶段时，应统一在 `AppStatus_Code_t` 中分配号段，避免同一个号码表示不同故障。
7. 栈占用百分比每秒刷新一次；只在显示任务调用 `UiInfoView_Tick()` 时读取。
8. `configUSE_TRACE_FACILITY = 1` 是栈占用百分比显示的前提。

### 5. 当前错误码表

码值定义在 `User/Inc/App/app_info.h` 的 `AppStatus_Code_t`，调用点使用枚举名，不再写裸数字。`rc` 表示 `Sensor_Status_t`：1=设备锁、2=I2C、3=ID、4=未就绪、5=未初始化、6=参数、7=CRC、8=超时；MPU 初始化还可能返回 `MPU_ErrorCode_t` 的 16~25。

| 代码 | 枚举名 | 含义 |
|---|---|---|
| 0 | — | 恢复正常（`AppStatus_Report(0)`） |
| 1 | `APP_STATUS_SENSOR_I2C_INIT` | 传感器公共 I2C 初始化失败 |
| 3 | `APP_STATUS_SENSOR_TASK` | 传感器任务创建失败（AHT21/气压共用） |
| 7 | `APP_STATUS_MOTION_QUEUE` | 运动任务队列创建失败 |
| 8 | `APP_STATUS_MOTION_TASK` | 运动任务创建失败 |
| 30+`rc` | `APP_STATUS_AHT_READ_BASE` | AHT21 读取返回通用错误 |
| 50+`rc` | `APP_STATUS_AHT_INIT_BASE` | AHT21 初始化返回通用错误 |
| 70+`rc` | `APP_STATUS_BARO_READ_BASE` | 气压读取返回通用错误 |
| 80+`rc` | `APP_STATUS_BARO_INIT_BASE` | 气压初始化返回通用错误 |
| 100+`rc` | `APP_STATUS_MPU_INIT_BASE` | MPU6050 初始化返回具体阶段（通用错误或 `MPU_ERR_*`） |

例：AHT21 读取 CRC 校验失败上报 `37`（30+7）；AHT21 初始化 I2C 失败上报 `52`（50+2）；MPU 加载 DMP 固件失败上报 `120`（100+20）；MPU 自检采样 I2C 错误上报 `102`（100+2）。

**码段分配约定**

| 区间 | 用途 |
|---|---|
| 1–8 | 启动阶段固定故障（2、4 随传感器队列移除废弃为空号） |
| 30–39 | AHT21 读取 |
| 50–59 | AHT21 初始化 |
| 70–79 | 气压读取 |
| 80–89 | 气压初始化 |
| 100–129 | MPU6050 初始化 |

新增传感器或阶段时，在 `AppStatus_Code_t` 里分配新的 10 值区间，不要复用已占用的号段。成功路径不再上报状态码（2026-12-08 清理）。

MPU 自检的某个轴不通过时（常见于启动时设备被移动或克隆芯片），`MPU_DMP_Init()` 仍返回成功，不显示故障码；本次不写零偏，由 `DMP_FEATURE_GYRO_CAL` 在静止后自动校准。原始自检位图保存在 `g_mpu_self_test_result`：bit0=陀螺失败、bit1=加速度计失败、0=自检采样阶段 I2C 错误、0xFF=未运行到自检；只有 I2C 错误会让初始化返回 `SENSOR_ERR_I2C`。

### 6. 新增错误码的建议流程

1. 在 `AppStatus_Code_t` 里分配码值：固定故障用具体名字，带返回值的用 `*_BASE + rc`。
2. 在真正可能失败的调用之后立即上报，不要只在上层统一上报。
3. 如果模块能够自动恢复，在恢复成功后调用 `AppStatus_Report(0U)`。
4. 调用处使用枚举名，例如 `AppStatus_Report(APP_STATUS_BARO_READ_BASE + (uint32_t)result);`。
5. 重新编译并烧录，进入“设置 -> 详细信息”，观察“系统状态”行最终稳定显示的内容。

### 7. 常见问题

#### 7.1 Info 页没有状态行

依次检查：

1. `TaskDisplay` 是否正在运行；
2. Info 页是否已经创建（`ui_Info != NULL`）；
3. 页面状态机是否在 Info 页 ACTIVE 时通过 `on_tick` 调用了 `UiInfoView_Tick()`；
4. 是否进入了“设置 -> 详细信息”页面。

#### 7.2 状态一直停留在旧数值

当前只显示“最后一次上报”，不会记录完整历史。请确认：

- 出错任务是否真的执行到了新的 `AppStatus_Report()`；
- 恢复后是否调用了 `AppStatus_Report(0U)`；
- 是否有更高优先级的任务长期阻塞显示任务。

#### 7.3 能不能直接在业务任务里显示文字

不能。业务任务只应调用 `AppStatus_Report()`。LVGL 只能在显示任务中访问，否则可能造成显示异常、死机或难以定位的竞态问题。

#### 7.4 为什么不用临界区

状态只有一个对齐的 32 位变量。Cortex-M4 上单次 32 位读写是原子的，读取方最多拿到“旧值”或“新值”，不会读到半个错误码；对“显示最后一个错误码”的语义没有影响。

### 8. 编译检查

修改 `app_info.c/.h`、`ui_info_view.c` 或 Keil 文件分组后，至少执行一次 Keil 编译，并确认：

```text
0 Error(s)
```

如果工程仍有上游警告，应确认本次修改的 UI、Task 文件没有新增警告。

---

## 附录 C：LVGL True Color Alpha 转 Indexed8 指南

### 基本用法

以下命令均在工程根目录执行：

```powershell
cd D:\Code\Keil\Project3_OVWatch
```

#### 只检查是否可转换

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --check
```

该命令不会生成或修改任何文件，只检查：

- 图片格式；
- 宽高和数据长度；
- RGBA 颜色数量；
- 转换后回读是否逐像素一致。

成功示例：

```text
foo: 25x25, colors=162, data_size=1649
Check passed; no file written.
```

#### 生成新的索引色文件

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c
```

默认输出：

```text
UI\images\foo_indexed8.c
```

输出文件中的变量名不变，不要同时把原文件和 `_indexed8.c` 加入编译，否则会出现重复符号。

#### 指定输出文件

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c -o .\UI\images\foo_indexed.c
```

如果目标文件已存在，需要加 `--force`：

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --force
```

#### 原地转换并备份原文件

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --in-place --backup
```

原文件会备份为：

```text
UI\images\foo.c.bak
```

确认转换结果无误后再删除备份。

#### LV_COLOR_16_SWAP=1

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --swap
```
