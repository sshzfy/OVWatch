# SquareLine 再生成检查清单

SquareLine Studio 1.6.3 导出会**覆盖** `UI/` 下所有生成文件，包括其中手工加入的调用。
每次重新导出后，按本清单逐项核对，确认下列手工内容仍然存在。

判断依据：`git diff UI/` 应当只出现「SquareLine 自身的改动」，不应出现「手工调用被删除」。

---

## 1. 必须恢复的 include 与调用

### `UI/screens/ui_Home.c`

```c
#include "ui_navigation.h"          // 第 7 行附近
```

三个图片按钮的回调必须调用导航：

| 控件 | 目标页 |
|---|---|
| `ui_TemperatureImgButton` | `UI_PAGE_ENVIRONMENT` |
| `ui_HumidityImgButton` | `UI_PAGE_ENVIRONMENT` |
| `ui_HeartrateImgButton` | `UI_PAGE_HEARTRATE` |

### `UI/screens/ui_Setting.c`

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

### `UI/screens/ui_Config.c`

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

### `UI/screens/ui_ClockDate.c`

这个页面不需要额外 include；`ui_event_ConfirmButton` 的 `LV_EVENT_CLICKED` 分支必须调用 `ConfirmClockDate(e)`，由 `UI/ui_events.c` 转发到 `User/Src/UI/ui_clock_view.c`。重新导出后请确认回调名未被恢复成旧名，并检查 `ui_DayRoller` 选项（见第 2 节）。

### `UI/ui_events.c`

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

### `UI/screens/ui_TouchCal.c`

这个页面是**手工维护**的，不属于标准导出结果。整文件都要检查：

- 头文件只包含 `ui_TouchCal.h`、`ui.h`、`ui_touchcal_view.h`；不要再包含 `app_touchcal.h`、`ui_navigation.h` 或已删除的 `ui_view.h`
- 页面文件不再包含返回定时器、进度回调、坐标校验或目标框尺寸计算；这些内容都在 `User/Src/UI/ui_touchcal_view.c`
- `ui_event_TouchCalClicked()` 在 `LV_EVENT_CLICKED` 时只调用 `UiTouchCalView_OnClick()`
- `ui_TouchCal_screen_init()` 开头保留 `if (ui_TouchCal != NULL) return;` 重入保护，末尾不注册任何回调
- `ui_TouchCal_screen_destroy()` 先调用 `UiTouchCalView_Deinit()`，再删除屏幕并把所有全局指针置 `NULL`
- 页面表的 TouchCal 项 `on_enter` 必须是 `UiTouchCalView_Load()`（在 `User/Src/UI/ui_navigation.c`）

> 页面回收启用后，`ui_TouchCal_screen_destroy()` 会在页面离开 1 s 后被调用，必须保证
> `UiTouchCalView_Deinit()`（内部删除返回定时器并结束校准）和所有全局指针置 NULL 都存在，否则会悬挂指针或残留校准状态。

### `UI/screens/ui_Info.c`

这个页面在生成结果上手工增加了两个运行时填充的占位控件，重新导出后必须保留：

- `ui_Panel3`：240×280，垂直滚动；
- `ui_StatusLabel`（y=200）：`ui_info_view.c` 填 `系统状态:正常/故障 E##`；
- `ui_SystemLabel`（y=230）：`ui_info_view.c` 每秒填 5 个任务的栈占用百分比（第一行总占用）。

`ui_info_view.c` 找不到 `ui_StatusLabel` / `ui_SystemLabel` 时会直接跳过更新，页面只剩静态信息。
不要再改成“运行时动态创建标签”，否则会和占位标签重叠。

---

## 1.1 页面生命周期相关约定

页面路由、返回栈、3 页缓存回收和所有 `on_enter/on_exit/on_tick` hook 都在 `User/Src/UI/ui_navigation.c` 中，由 SquareLine 重新导出不会覆盖。但生成文件必须满足以下约定，否则回收后重新 `init` 会出问题：

- 11 个页面的 `ui_<Page>_screen_init()` / `ui_<Page>_screen_destroy()` 名称不能改；`ui_navigation.c` 的 `s_pages[]` 直接引用它们。
- 每个 `ui_<Page>_screen_destroy()` 必须 `lv_obj_del(ui_<Page>)` 并把该页所有屏幕/子控件全局指针置 `NULL`（部分页面还应在 `screen_init` 开头保留 `if (ui_<Page> != NULL) return;`）。
- 页面业务逻辑仍放在 `User/Src/UI/ui_*_view.c`；`ui_StatusLabel` / `ui_SystemLabel` 只作为 Info 页占位标签，不要在生成文件里加入 LVGL 堆调试文本。
- `UI/ui.c::ui_destroy()` 是生成函数且漏了 `ui_ClockDate_screen_destroy()`，当前未使用；关闭/重启路径应使用 `UiNavigation_DestroyAll()`，不要依赖 `ui_destroy()`。
- 页面表 `s_pages[]` 中 Timer/Heartrate/Compass 的 hook 位置为预留注释，实际接入时在 view 层实现再绑定，不需要改生成文件。

---

## 2. 需要修正的导出缺陷

### `ui_DayRoller` 选项

导出后可能多出 `06 07 08 09 10 11 12` 等错误项（在 `31` 之后）。
这会让「按索引定位选中日」取到错误日期。请删除多余项，保持 `01`–`31`。

### 字体与图片

- `ui.h` 中的 `LV_IMG_DECLARE()` 必须与实际存在的 `UI/images/*.c` 一致。
- 重新导出可能把 `indexed8` 图片还原成 True Color Alpha，导致 flash 显著增大。
  转换见 `Docs/OV-Watch_Development_Notes.md` 的 2.1 节。

### `ui_img_bluetooth_png.c`

工程中没有页面使用它，链接器会自动剔除。若导出新增了对它的引用，需一并检查。

---

## 3. 导出后必做的检查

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

## 4. 编译验证

```powershell
cmd /c "D:\Keil5\UV4\UV4.exe -r MDK-ARM\Project3_OVWatch.uvprojx -j0 -o tmp\build.log" 2>&1 | Out-Null
Select-String -Path 'MDK-ARM/Project3_OVWatch/Project3_OVWatch.build_log.htm' -Pattern 'Error\(s\)|Program Size'
```

要求：`0 Error(s)`，且项目自有文件（`BSP/`、`Task/`、`User/`、`UI/`）没有新增警告。
