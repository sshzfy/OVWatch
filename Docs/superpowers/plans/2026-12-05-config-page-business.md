# 设置页业务与 ui_time_math 合并 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让设置页的亮度滑块、亮屏时间下拉框、常亮开关、抬腕开关真正生效（掉电保存本轮不做），并把 `ui_time_math.h` 合并进 `ui_view`。

**Architecture:** 设置状态、控件回显、屏幕超时状态机统一放在 `User/Src/UI/ui_view.c` + `User/Inc/UI/ui_view.h`，不新建 App 层或独立 settings view 文件。`ui_view.h` 保持不依赖 LVGL：对外暴露按值传参的 setter 与查询接口；`UI/screens/ui_Config.c` 里的薄包装函数负责从 LVGL 控件读值再调用 setter。配置只存 RAM（静态变量），后续接 EEPROM 时只改 `ui_view.c`。

**Tech Stack:** STM32F411 + FreeRTOS + LVGL 8.3.11（16 位色深）+ Keil MDK（ARMCC，C99 已开启）

**Spec:** 无独立设计文档；设计决策见本文件头部与 `Docs/superpowers/plans/2026-12-04-cleanup-and-core-features.md` 的 Task 6/7/8。

## Global Constraints

- **不要执行任何 `git add` / `git commit` / `git reset`。** 用户明确要求本轮不提交。
- **不写 EEPROM。** 设置值只保存在 RAM，重启恢复默认。EEPROM 配置区后续重新规划，本轮不得占用 `0x10` 之后的地址。
- **抬腕亮屏本轮只存开关值，不接运动逻辑。** `TaskMotion_ConsumeWristEvent()` 尚不存在，不得调用或伪造。
- **`lv_*` API 只能在 `TaskDisplay` 任务上下文调用。** `UiConfigView_Init/Load/Tick` 均由显示任务调用，其他任务不得调用。
- **`ui_view.h` 不得 include LVGL 头文件**，避免所有包含者被动依赖 LVGL。需要 LVGL 类型的逻辑全部留在 `ui_view.c` 与 `ui_Config.c`。
- **亮度下限 10%，上限 100%。** 0% 只由熄屏内部使用，不允许控件直接到达。
- **默认值：亮度 100%、亮屏时间 15 s（下拉索引 2）、常亮关、抬腕关。**
- **基线构建：`0 Error(s)`，24 Warning(s)，`Code=163548 RO-data=231452 RW-data=1232 ZI-data=97448`。** 本批任务结束后警告数不得超过 24；若新增警告必须在同一任务内消除。
- **Keil 构建命令：** `cmd /c "D:\Keil5\UV4\UV4.exe -r MDK-ARM\Project3_OVWatch.uvprojx -j0 -o <log>"`
- **无主机测试框架。** `ui_view.c` 强依赖 LVGL 与 FreeRTOS，无法在 PC 上链接。每个任务的验证方式为：Keil 全量构建 + 指定 `Select-String` 断言 + 上板清单，不使用 TDD 循环。

## Review Focus

1. **熄屏后第一次触摸穿透到控件**：用户点一下屏幕唤醒，结果误触发按钮或滑块。期望：该次触摸只唤醒，不产生 `LV_EVENT_CLICKED`。
2. **滑动手势唤醒顺带回退页面**：熄屏时右滑唤醒，屏幕亮起同时退回上一页。期望：唤醒接触期间的手势全部丢弃，包括松手那一帧才上报的手势。
3. **亮度调到最低后屏幕全黑**：滑块允许 0% 时，熄屏再唤醒仍是黑屏。期望：亮度范围 10–100。
4. **触摸校准被熄屏打断**：校准时两次点击间隔超过超时时间，屏幕变黑。期望：`Touch_CalIsActive()` 为真时不计时、不息屏。
5. **开关点击一次后失效**：当前 `ui_event_ConfigSwitch1` 把开关自己的 `CLICKABLE` 标志取反。期望：删除该错误绑定，四个控件各自绑定真实回调。

---

### Task 1: 合并 `ui_time_math.h` 到 `ui_view`

**Files:**
- Delete: `User/Inc/UI/ui_time_math.h`
- Modify: `User/Inc/UI/ui_view.h`
- Modify: `User/Src/UI/ui_view.c`
- Modify: `UI/ui_events.c:9,49`

**Interfaces:**
- Consumes: 无
- Produces: `bool UiClockTime_IsValid24(uint8_t hours, uint8_t minutes, uint8_t seconds);` — 声明在 `ui_view.h`

- [ ] **Step 1: 确认唯一调用点**

Run:
```powershell
Select-String -Path UI\*.c,UI\screens\*.c,User\Src\**\*.c,User\Inc\**\*.h -Pattern 'ui_time_math|UiClockTime_IsValid24'
```
Expected: 只有 `UI/ui_events.c:9`（include）、`UI/ui_events.c:49`（调用）、`User/Inc/UI/ui_time_math.h:12`（定义）三处。

- [ ] **Step 2: 在 `ui_view.h` 增加声明**

`ui_view.h` 当前只有 `#include <stdbool.h>`，先补 `#include <stdint.h>`，再在 `UiClockView_LoadClockEditor` 声明之后追加：
```c
    /** @brief 判断 24 小时制时间是否合法（时 < 24、分 < 60、秒 < 60） */
    bool UiClockTime_IsValid24(uint8_t hours, uint8_t minutes, uint8_t seconds);
```

- [ ] **Step 3: 在 `ui_view.c` 实现**

函数体与 `ui_time_math.h` 原实现一致，放在 `UiClockView_LoadClockEditor()` 之前：
```c
bool UiClockTime_IsValid24(uint8_t hours, uint8_t minutes, uint8_t seconds)
{
    return (hours < 24U) && (minutes < 60U) && (seconds < 60U);
}
```

- [ ] **Step 4: 改 `ui_events.c` 的 include**

把 `#include "ui_time_math.h"` 换成 `#include "ui_view.h"`。调用点 `UiClockTime_IsValid24(...)` 保持不变。

- [ ] **Step 5: 删除头文件**

Run:
```powershell
Remove-Item User\Inc\UI\ui_time_math.h
```
Expected: 文件不存在。`UI/filelist.txt`、`UI/CMakeLists.txt`、`Project3_OVWatch.uvprojx` 都只列 `.c`，无需改动。

- [ ] **Step 6: 构建验证**

Run:
```powershell
cmd /c "D:\Keil5\UV4\UV4.exe -r MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_config_01.log"
Select-String -Path tmp\build_config_01.log -Pattern 'Program Size|Error\(s\)|Warning\(s\)' | ForEach-Object { $_.Line.Trim() }
```
Expected: `0 Error(s)`，24 警告，`Code` 与基线相差不超过 ±8 字节。

---

### Task 2: 在 `ui_view` 增加设置状态与 setter

**Files:**
- Modify: `User/Inc/UI/ui_view.h`
- Modify: `User/Src/UI/ui_view.c`

**Interfaces:**
- Consumes: `Lcd_SetBacklightPercent(uint8_t percent)`（`lcd.h`）、`ui_Slider1` / `ui_ConfigDropdown0` / `ui_ConfigSwitch0` / `ui_ConfigSwitch1` / `ui_ConfigLabel4`（`screens/ui_Config.h`）
- Produces（全部声明在 `ui_view.h`，均不依赖 LVGL 类型）:
  - `#define UI_CONFIG_BRIGHTNESS_MIN      10U`
  - `#define UI_CONFIG_BRIGHTNESS_MAX      100U`
  - `#define UI_CONFIG_TIMEOUT_COUNT       5U`
  - `void UiConfigView_Load(void);` — 从 RAM 状态回显到四个控件
  - `void UiConfigView_SetBrightness(uint8_t percent);` — 立即应用背光并更新标签
  - `void UiConfigView_SetTimeoutIndex(uint8_t index);`
  - `void UiConfigView_SetWristWake(bool enabled);`
  - `void UiConfigView_SetAlwaysOn(bool enabled);`
  - `uint8_t UiConfigView_GetBrightness(void);`
  - `bool UiConfigView_GetAlwaysOn(void);`
  - `uint32_t UiConfigView_GetTimeoutMs(void);`

- [ ] **Step 1: 在 `ui_view.h` 增加宏与声明**

在 `ui_view.h` 的 `UiClockTime_IsValid24` 声明之后追加上述三个宏与八个函数声明。**不要** include `lvgl/lvgl.h` 或 `screens/ui_Config.h`。

- [ ] **Step 2: 在 `ui_view.c` 增加 include 与静态状态**

include 区补：
```c
#include "lcd.h"
#include "screens/ui_Config.h"
```

在静态变量区（`s_last_activity_ms` 之前）追加：
```c
#define UI_CONFIG_DEFAULT_BRIGHTNESS    100U // 与 TASK_INIT_BACKLIGHT_PERCENT 保持一致
#define UI_CONFIG_DEFAULT_TIMEOUT_INDEX 2U   // 0=5s 1=10s 2=15s 3=30s 4=60s

static const uint32_t s_config_timeout_seconds[UI_CONFIG_TIMEOUT_COUNT] = {5U, 10U, 15U, 30U, 60U}; // 亮屏时间档位
static uint8_t s_config_brightness = UI_CONFIG_DEFAULT_BRIGHTNESS;    // 当前亮度百分比
static uint8_t s_config_timeout_index = UI_CONFIG_DEFAULT_TIMEOUT_INDEX; // 当前亮屏时间档位
static bool s_config_always_on = false;  // 屏幕常亮
static bool s_config_wrist_wake = false; // 抬腕亮屏（本轮仅保存开关值）
```

- [ ] **Step 3: 实现 `UiConfigView_Load`**

```c
void UiConfigView_Load(void)
{
    if (ui_Config == NULL)
    {
        return;
    }

    if (ui_Slider1 != NULL)
    {
        lv_slider_set_range(ui_Slider1, UI_CONFIG_BRIGHTNESS_MIN, UI_CONFIG_BRIGHTNESS_MAX);
        lv_slider_set_value(ui_Slider1, s_config_brightness, LV_ANIM_OFF);
    }
    if (ui_ConfigLabel4 != NULL)
    {
        lv_label_set_text_fmt(ui_ConfigLabel4, "%d%%", (int)s_config_brightness);
    }
    if (ui_ConfigDropdown0 != NULL)
    {
        lv_dropdown_set_selected(ui_ConfigDropdown0, s_config_timeout_index);
    }
    if (ui_ConfigSwitch0 != NULL)
    {
        if (s_config_wrist_wake) { lv_obj_add_state(ui_ConfigSwitch0, LV_STATE_CHECKED); }
        else { lv_obj_clear_state(ui_ConfigSwitch0, LV_STATE_CHECKED); }
    }
    if (ui_ConfigSwitch1 != NULL)
    {
        if (s_config_always_on) { lv_obj_add_state(ui_ConfigSwitch1, LV_STATE_CHECKED); }
        else { lv_obj_clear_state(ui_ConfigSwitch1, LV_STATE_CHECKED); }
    }
}
```

- [ ] **Step 4: 实现四个 setter**

```c
void UiConfigView_SetBrightness(uint8_t percent)
{
    if (percent < UI_CONFIG_BRIGHTNESS_MIN) { percent = UI_CONFIG_BRIGHTNESS_MIN; }
    if (percent > UI_CONFIG_BRIGHTNESS_MAX) { percent = UI_CONFIG_BRIGHTNESS_MAX; }

    s_config_brightness = percent;
    Lcd_SetBacklightPercent(s_config_brightness);

    if (ui_ConfigLabel4 != NULL)
    {
        lv_label_set_text_fmt(ui_ConfigLabel4, "%d%%", (int)s_config_brightness);
    }
}

void UiConfigView_SetTimeoutIndex(uint8_t index)
{
    if (index >= UI_CONFIG_TIMEOUT_COUNT)
    {
        index = UI_CONFIG_DEFAULT_TIMEOUT_INDEX;
    }

    s_config_timeout_index = index;
}

void UiConfigView_SetWristWake(bool enabled)
{
    s_config_wrist_wake = enabled;
}

void UiConfigView_SetAlwaysOn(bool enabled)
{
    s_config_always_on = enabled;

    /* 从熄屏状态打开常亮时立即点亮，否则用户会以为开关无效 */
    if ((enabled == true) && (s_screen_on == false))
    {
        s_screen_on = true;
        Lcd_SetBacklightPercent(s_config_brightness);
    }
}
```
`s_screen_on` 在 Task 4 定义；本任务先在同一位置加 `static bool s_screen_on = true;`，Task 4 直接复用。

- [ ] **Step 5: 实现三个 getter**

```c
uint8_t UiConfigView_GetBrightness(void)
{
    return s_config_brightness;
}

bool UiConfigView_GetAlwaysOn(void)
{
    return s_config_always_on;
}

uint32_t UiConfigView_GetTimeoutMs(void)
{
    return s_config_timeout_seconds[s_config_timeout_index] * 1000U;
}
```

- [ ] **Step 6: 构建验证**

Run:
```powershell
cmd /c "D:\Keil5\UV4\UV4.exe -r MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_config_02.log"
Select-String -Path tmp\build_config_02.log -Pattern 'Program Size|Error\(s\)|Warning\(s\)' | ForEach-Object { $_.Line.Trim() }
```
Expected: `0 Error(s)`，24 警告。此时这些接口尚无调用者，链接器会丢弃它们（预期，Task 3/4 接线后消失）。

---

### Task 3: 把 `ui_Config.c` 的四个控件接到真实回调

**Files:**
- Modify: `UI/screens/ui_Config.c`（删除 `ui_event_ConfigSwitch1`，新增四个包装函数与事件注册，`ui_ConfigLabel5` 文本改 `"10%"`）
- Modify: `UI/screens/ui_Config.h`（删除 `ui_event_ConfigSwitch1` 声明，新增四个声明）
- Modify: `User/Src/UI/ui_navigation.c:107-110`（进入 Config 页调用 `UiConfigView_Load()`）

**Interfaces:**
- Consumes: Task 2 的 `UiConfigView_Load` 与四个 `UiConfigView_Set*`
- Produces: `void ui_event_ConfigBrightness/Timeout/Wrist/AlwaysOn(lv_event_t *e);`

- [ ] **Step 1: 删除错误绑定**

删除 `ui_Config.c:23-31` 整个 `ui_event_ConfigSwitch1` 函数，以及 `ui_Config.h:20` 的声明；删除 `ui_Config.c:215` 的 `lv_obj_add_event_cb(ui_ConfigSwitch1, ui_event_ConfigSwitch1, LV_EVENT_ALL, NULL);`。

- [ ] **Step 2: 新增四个薄包装函数**

在 `ui_Config.c` 原事件函数位置（`ui_event_TouchCalibrationButton` 之前）写：
```c
void ui_event_ConfigBrightness(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED)
    {
        UiConfigView_SetBrightness((uint8_t)lv_slider_get_value(lv_event_get_target(e)));
    }
}

void ui_event_ConfigTimeout(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED)
    {
        UiConfigView_SetTimeoutIndex((uint8_t)lv_dropdown_get_selected(lv_event_get_target(e)));
    }
}

void ui_event_ConfigWrist(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED)
    {
        UiConfigView_SetWristWake(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
    }
}

void ui_event_ConfigAlwaysOn(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED)
    {
        UiConfigView_SetAlwaysOn(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
    }
}
```
文件顶部 include 区补 `#include "ui_view.h"`。

- [ ] **Step 3: 注册事件**

把 `ui_Config_screen_init()` 末尾的两行事件注册替换为：
```c
    lv_obj_add_event_cb(ui_Slider1, ui_event_ConfigBrightness, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ui_ConfigDropdown0, ui_event_ConfigTimeout, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ui_ConfigSwitch0, ui_event_ConfigWrist, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ui_ConfigSwitch1, ui_event_ConfigAlwaysOn, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ui_ConfigButton1, ui_event_TouchCalibrationButton, LV_EVENT_CLICKED, NULL);
```
最后一行是原有的触摸校准绑定，保留。

- [ ] **Step 4: 修正滑块下限标签**

`ui_Config.c` 中 `lv_label_set_text(ui_ConfigLabel5, "0%");` 改为 `"10%"`。

- [ ] **Step 5: 进入页面时回显**

`ui_navigation.c:107-110` 的 if/else 链末尾加一个分支：
```c
    else if (page == UI_PAGE_CONFIG)
    {
        UiConfigView_Load();
    }
```

- [ ] **Step 6: 在 `ui_Config.h` 声明四个包装函数**

```c
extern void ui_event_ConfigBrightness(lv_event_t * e);
extern void ui_event_ConfigTimeout(lv_event_t * e);
extern void ui_event_ConfigWrist(lv_event_t * e);
extern void ui_event_ConfigAlwaysOn(lv_event_t * e);
```

- [ ] **Step 7: 构建验证**

Run:
```powershell
cmd /c "D:\Keil5\UV4\UV4.exe -r MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_config_03.log"
Select-String -Path tmp\build_config_03.log -Pattern 'Program Size|Error\(s\)|Warning\(s\)' | ForEach-Object { $_.Line.Trim() }
```
Expected: `0 Error(s)`，24 警告。

- [ ] **Step 8: 确认没有遗留的错误绑定**

Run:
```powershell
Select-String -Path UI\screens\ui_Config.c,UI\screens\ui_Config.h,User\Src\UI\*.c -Pattern 'ui_event_ConfigSwitch1|LV_OBJ_FLAG_CLICKABLE, _UI_MODIFY_FLAG_TOGGLE'
```
Expected: 无输出。

---

### Task 4: 屏幕超时状态机

**Files:**
- Modify: `User/Inc/UI/ui_view.h`
- Modify: `User/Src/UI/ui_view.c`
- Modify: `Task/Src/task_display.c:52-92`

**Interfaces:**
- Consumes: `TaskInput_GetTouchState(TaskInput_TouchState_t *)`、`Touch_CalIsActive(void)`、`lv_tick_get(void)`、`Lcd_SetBacklightPercent(uint8_t)`
- Produces:
  - `void UiConfigView_Init(void);` — 初始化计时基准并应用默认亮度
  - `bool UiConfigView_Tick(void);` — 每轮显示循环调用；返回 `true` 表示本轮刚从熄屏状态唤醒
  - `bool UiConfigView_ShouldIgnoreGesture(void);` — 唤醒接触未完全结束时返回 `true`
  - `bool UiConfigView_IsScreenOn(void);`

**行为规则：**
- 无触摸且未处于「屏幕常亮」时，超过 `UiConfigView_GetTimeoutMs()` 后调用 `Lcd_SetBacklightPercent(0)` 熄屏。
- 熄屏期间任意触摸按下：恢复配置亮度、置 `s_screen_on = true`、置 `s_wake_touch_active = true`，并返回 `true`。
- `s_wake_touch_active` 只有在连续**两次**采样都检测到松手后才清除。原因：CST816 的手势寄存器可能在松手那一帧才上报滑动，若第一帧松手就解除拦截，唤醒手势会漏网导致页面被退回。
- `Touch_CalIsActive()` 为真时重置计时且不息屏。

- [ ] **Step 1: 增加状态变量**

在 Task 2 的静态变量区追加（`s_screen_on` 若已在 Task 2 定义则复用）：
```c
static bool s_screen_on = true;          // 屏幕当前是否点亮
static bool s_wake_touch_active = false; // 唤醒后的接触是否仍在拦截手势
static uint8_t s_released_samples = 0U;  // 连续松手采样计数
static uint32_t s_last_activity_ms = 0U; // 最近一次触摸活动时间（lv_tick_get 毫秒）
```

- [ ] **Step 2: 实现 `UiConfigView_Init`**

```c
void UiConfigView_Init(void)
{
    s_screen_on = true;
    s_wake_touch_active = false;
    s_released_samples = 0U;
    s_last_activity_ms = lv_tick_get();
    Lcd_SetBacklightPercent(s_config_brightness);
}
```

- [ ] **Step 3: 实现 `UiConfigView_Tick`**

```c
bool UiConfigView_Tick(void)
{
    TaskInput_TouchState_t touch_state;
    bool pressed;
    bool wake = false;
    uint32_t now_ms = lv_tick_get();

    if (Touch_CalIsActive() == true)
    {
        s_last_activity_ms = now_ms;
        return false;
    }

    pressed = (TaskInput_GetTouchState(&touch_state) == true) &&
              (touch_state.finger_count != 0U) && (touch_state.finger_count != 0xFFU);

    if (pressed == true)
    {
        s_last_activity_ms = now_ms;
        s_released_samples = 0U;

        if (s_screen_on == false)
        {
            s_screen_on = true;
            s_wake_touch_active = true;
            Lcd_SetBacklightPercent(s_config_brightness);
            wake = true;
        }
    }
    else
    {
        if (s_released_samples < 2U)
        {
            s_released_samples++;
        }
        else
        {
            s_wake_touch_active = false; /* 连续两帧松手后才允许手势重新生效 */
        }

        if ((s_screen_on == true) && (s_config_always_on == false) &&
            ((uint32_t)(now_ms - s_last_activity_ms) >= UiConfigView_GetTimeoutMs()))
        {
            s_screen_on = false;
            Lcd_SetBacklightPercent(0U);
        }
    }

    return wake;
}
```

- [ ] **Step 4: 实现两个查询接口**

```c
bool UiConfigView_ShouldIgnoreGesture(void)
{
    return s_wake_touch_active;
}

bool UiConfigView_IsScreenOn(void)
{
    return s_screen_on;
}
```

- [ ] **Step 5: 在 `task_display.c` 接线**

在 `UiNavigation_Init();` 之后加 `UiConfigView_Init();`。

主循环中，`lv_tick_inc` 之后、`gesture_id = TaskInput_ConsumeGesture();` 之前插入：
```c
        /* 熄屏/唤醒状态机：必须先于手势处理，保证唤醒触摸不穿透到控件 */
        if (UiConfigView_Tick() == true)
        {
            lv_port_indev_cancel_press();
        }
```

把原手势判断：
```c
        gesture_id = TaskInput_ConsumeGesture();
        if ((gesture_id != NOGESTURE) && (Touch_CalIsActive() == false))
```
改为：
```c
        gesture_id = TaskInput_ConsumeGesture();
        if (UiConfigView_ShouldIgnoreGesture() == true)
        {
            gesture_id = NOGESTURE; /* 唤醒接触期间的手势一律丢弃 */
        }
        if ((gesture_id != NOGESTURE) && (Touch_CalIsActive() == false))
```
这样即使手势在松手帧才上报，也已经出队并被清空。

- [ ] **Step 6: 构建验证**

Run:
```powershell
cmd /c "D:\Keil5\UV4\UV4.exe -r MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_config_04.log"
Select-String -Path tmp\build_config_04.log -Pattern 'Program Size|Error\(s\)|Warning\(s\)' | ForEach-Object { $_.Line.Trim() }
```
Expected: `0 Error(s)`，24 警告。

- [ ] **Step 7: 确认接线进入链接**

Run:
```powershell
Select-String -Path MDK-ARM\Project3_OVWatch\Project3_OVWatch.map -SimpleMatch 'UiConfigView_Tick','UiConfigView_Load','UiConfigView_SetBrightness' | Select-Object -First 6 | ForEach-Object { $_.Line.Trim() }
Select-String -Path MDK-ARM\Project3_OVWatch\Project3_OVWatch.map -Pattern 'Removing .*ui_view\.o' | ForEach-Object { $_.Line.Trim() }
```
Expected: 前一条能看到 `task_display.o` / `ui_navigation.o` / `ui_Config.o` 的引用；后一条只允许出现 `UiSensorView_UpdateHeartrate`（已知空壳，属既有待删范围）。

---

### Task 5: 上板检查与文档同步

**Files:**
- Modify: `Docs/OV-Watch_Development_Notes.md`
- Modify: `Docs/superpowers/plans/2026-12-04-cleanup-and-core-features.md`

**Interfaces:**
- Consumes: Task 1–4 全部产出
- Produces: 无

- [ ] **Step 1: 上板验证清单**

1. 进设置页，滑块显示 100%，右侧标签显示 `100%`；
2. 拖到 10%，屏幕立即变暗，标签同步 `10%`；拖到 100% 立即变亮；
3. 下拉框选 5s，返回首页静置 5 秒 → 熄屏；
4. 熄屏时点屏幕 → 立即恢复亮度，且该次点击不触发任何控件；
5. 熄屏时右滑 → 只亮屏，不返回上一页；
6. 下拉框选 15s，打开「屏幕常亮」→ 静置 60 秒不熄屏；关闭后 15 秒熄屏；
7. 熄屏状态下打开「屏幕常亮」→ 立即点亮；
8. 「抬腕亮屏」开关能拨动并保持显示状态，无其他效果（符合本轮范围）；
9. 退出设置页再进入 → 四个控件保持刚才的值；
10. 拖动亮度滑块全程不触发返回（对应开发记录 3.4 的回归项）。

- [ ] **Step 2: 更新构建数字**

`Docs/OV-Watch_Development_Notes.md` 第 1.3 节替换为本次实测的 `Code/RO-data/RW-data/ZI-data` 与警告数。

- [ ] **Step 3: 新增设置页章节**

在 2.12 之后追加 `### 2.13 设置页与屏幕超时`，说明：
- 设置状态只存 RAM，重启恢复默认；EEPROM 配置区后续重新规划；
- 默认值：亮度 100%、亮屏 15 s、常亮关、抬腕关；
- 亮度范围 10–100，0% 仅供熄屏内部使用；
- 熄屏只关背光，不关 LCD 电源、不进入触摸休眠；
- 唤醒触摸通过 `lv_port_indev_cancel_press()` 拦截；唤醒接触期间及随后两帧的手势全部丢弃；
- 触摸校准期间不息屏；
- 抬腕开关仅保存状态，等 Task 5b 运动判定完成后接入。

- [ ] **Step 4: 更新计划文档状态**

`Docs/superpowers/plans/2026-12-04-cleanup-and-core-features.md`：
- 任务总览表 Task 7 状态改为 **已完成（2026-12-05）**，产出写「开关/滑块/下拉真实生效（RAM 保存）」；
- Task 8 状态改为 **部分完成**，注明「熄灭/触摸唤醒已实现，抬腕唤醒待 Task 5b」；
- 在「执行记录」表追加一行本轮内容与构建结果。

- [ ] **Step 5: 最终全量构建**

Run:
```powershell
cmd /c "D:\Keil5\UV4\UV4.exe -r MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build_config_05.log"
Select-String -Path tmp\build_config_05.log -Pattern 'Program Size|Error\(s\)|Warning\(s\)' | ForEach-Object { $_.Line.Trim() }
```
Expected: `0 Error(s)`，24 警告。

- [ ] **Step 6: 不要提交**

Run:
```powershell
git status --short
```
Expected: 改动全部处于未暂存/未跟踪状态。**不要执行 `git add` 或 `git commit`。**
