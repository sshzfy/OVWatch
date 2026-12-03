# 触摸校准设计（极简版）

- 日期：2026-12-02
- 状态：已实施
- 范围：单区域 5 次点击，计算并保存 X/Y 固定偏移
- 适用场景：普通点击和滑动，不要求高精度绝对定位
- 不包含：缩放、旋转、轴交换和非线性校正

## 1. 设计结论

```text
中央十字 -> 点击 5 次 -> 求平均原始坐标 -> 计算相对屏幕中心的偏移
          -> 写入 BL24C02F -> 后续触摸自动加偏移
```

校准只保存：

```text
offset_x = 屏幕中心 X - 5 次点击平均 X
offset_y = 屏幕中心 Y - 5 次点击平均 Y
```

偏移范围限制为 `-60..60 px`。

## 2. 校准逻辑放在 touch.c

不单独创建校准模块。`BSP/Src/touch.c` 和 `BSP/Inc/touch.h` 同时负责：

- CST816T 原始坐标读取。
- 校准点击累计。
- 偏移计算与范围检查。
- BL24C02F 校准记录读写。
- 正常触摸坐标转换。

主要接口：

```c
bool Touch_CalibrationLoad(void);
void Touch_CalibrationBegin(void);
void Touch_CalibrationEnd(void);
uint8_t Touch_CalibrationAddPoint(uint16_t raw_x, uint16_t raw_y);
bool Touch_CalibrationIsActive(void);
```

### 2.1 Touch_Read 行为

- 校准模式：`Touch_Read()` 返回 CST816T 原始坐标。
- 正常模式：`Touch_Read()` 在返回前自动应用 X/Y 偏移并限制到屏幕范围。

因此 `lv_port_indev.c`、`TaskInput` 和滑动导航都不需要处理校准偏移。

## 3. 点击累计

每个点击调用一次 `Touch_CalibrationAddPoint()`。该函数直接返回当前进度 `0..5`。

- 边框外点击返回当前进度，不累加。
- 第 1～4 次返回 `1..4`。
- 第 5 次计算平均坐标、保存记录并返回 `5`。
- 偏移异常时清空累计并返回 `0`。
- `Touch_CalibrationBegin()` 会先写入零记录，删除旧校准参数并进入校准模式。

校准完成后调用 `Touch_CalibrationEnd()`，恢复使用校准后的正常坐标。

## 4. 校准页面

页面只保留 4 个元素：

- 96 x 96 px 的目标边框。
- 中央红色圆点。
- 一行提示文字：`点击红点区域5次`。
- 一行 `x/5` 进度文字。

不再使用标题、状态提示、圆形目标、进度圆点或独立全屏点击层。

整个屏幕本身设置 `LV_OBJ_FLAG_CLICKABLE` 并接收 `LV_EVENT_CLICKED`。点击坐标通过 `lv_event_get_indev()` 和 `lv_indev_get_point()` 读取。

框外点击被直接忽略。完成或保存失败后不显示额外文字，约 300 ms 后自动返回上一页面。

## 5. 启动与设置入口

- `TaskInit` 初始化 BL24C02F。
- `TaskDisplay` 在注册 LVGL 输入设备前调用 `Touch_CalibrationLoad()`。
- 无有效记录时自动打开校准页面。
- 有有效记录时直接进入首页。
- 配置页保留“触摸校准”按钮用于重新校准。
- 每次进入校准都会调用 `Touch_CalibrationBegin()`，先删除旧 EEPROM 参数和当前偏移。
- 校准期间 `TaskDisplay` 忽略滑动手势导航。

## 6. BL24C02F 记录

校准记录固定占用 `0x00..0x0F` 共 16 字节：

| 偏移 | 长度 | 内容 |
| --- | --- | --- |
| 0x00 | 4 | 魔数 `TCAL` |
| 0x04 | 1 | 版本号 3 |
| 0x05 | 1 | 标志位 0 |
| 0x06 | 2 | `offset_x`，int16 小端 |
| 0x08 | 2 | `offset_y`，int16 小端 |
| 0x0A | 2 | 保留 |
| 0x0C | 2 | CRC16 |
| 0x0E | 2 | 保留 |

CRC 使用 CRC-16/CCITT-FALSE：多项式 `0x1021`，初值 `0xFFFF`，不反射，不异或。

保存后立即回读并比较全部 16 字节。记录损坏时使用零偏移，并在下次启动重新校准。

记录版本升级为 3。首次加载到旧版本或损坏的非空记录时，驱动会向 EEPROM 写入 16 个零字节完成物理清除，然后返回无效状态并触发校准。空白 x00 或 xFF 记录不会重复擦写。

## 7. 错误处理

| 场景 | 处理 |
| --- | --- |
| EEPROM 无有效记录 | 使用零偏移，进入校准 |
| EEPROM 读取失败 | 使用零偏移，进入校准 |
| 点击落在 96 x 96 目标框外 | 丢弃该次点击，进度不变，不显示额外文字 |
| 偏移超过 ±60 px | 清空本次点击，提示重试 |
| EEPROM 保存失败 | 本次运行继续使用新偏移，提示保存失败 |
| 记录 CRC/魔数/版本错误 | 写入零记录清除，使用零偏移并重新校准 |
| 校准期间滑动 | 忽略页面导航手势 |

## 8. 测试

主机测试编译真实 `BSP/Src/touch.c`，使用模拟 GPIO、软件 I2C、FreeRTOS 和 BL24C02F。

覆盖：

- 5 次点击平均与偏移计算。
- 偏移超限后重新开始。
- 16 字节记录编码与 CRC。
- EEPROM 写失败时 RAM 偏移仍生效。
- 记录加载、CRC 错误、魔数错误、版本错误。
- 旧版本记录自动物理清除且只清除一次。
- 目标框外点击被丢弃，不改变进度。
- 坐标偏移和屏幕边界限制。

测试命令见 `Tests/TouchCalibration/README.md`。

## 9. 代码落点

```text
BSP/Inc/touch.h
BSP/Src/touch.c
    校准状态、CRC、EEPROM 读写、偏移应用

UI/screens/ui_TouchCal.h
UI/screens/ui_TouchCal.c
    极简校准页面

Task/Src/task_display.c
    加载校准参数、启动首次校准、校准期间忽略手势

Task/Src/task_init.c
    初始化 BL24C02F

UI/screens/ui_Config.c
    重新校准入口
```

## 10. 验收标准

- 校准只采集 5 次点击。
- 页面只有一个目标框、一个十字、一行提示和一行进度。
- 目标框外点击不参与平均。
- 校准算法和坐标转换全部位于 `touch.c`。
- 校准后点击和滑动正常工作。
- 断电重启后自动加载偏移。
- 无有效记录或记录损坏时清除旧记录并重新校准。
- 主机测试通过，Keil 构建零错误。
