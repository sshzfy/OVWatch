# SquareLine 页面接入说明

## 当前状态

当前页面已由 SquareLine Studio 1.6.3 重新导出为：

```text
LVGL version: 8.3.11
LV_COLOR_DEPTH: 16
LV_COLOR_16_SWAP: 0
```

Keil 工程直接编译 `UI/images/` 下页面实际引用的 18 张 LVGL 8 图片，不再需要 `lvgl_ui_assets.c` 兼容文件。

其中 16 张不超过 256 种 RGBA 颜色的图片已转换为 `LV_IMG_CF_INDEXED_8BIT`，颜色和 Alpha 与转换前逐像素一致。`face.png`（323 色）和 `setting.png`（371 色）超过 256 色，仍保留 `LV_IMG_CF_TRUE_COLOR_ALPHA`。

## 图片规则

`UI/ui.h` 中共声明了 18 张图片，工程已逐一加入 Keil：

- temperature
- humidity
- heartrate
- heartbeat
- bluetooth
- stopwatch
- calendar
- environment
- health
- compass
- setting
- information
- flag
- start
- restart
- pause
- face
- pointer

以下两个文件仍是旧的 LVGL 9 描述符，但没有任何页面声明或引用它们，因此没有加入 Keil：

```text
UI/images/ui_img_humidity_main_png.c
UI/images/ui_img_temperature_main_png.c
```

不要在未转换的情况下把它们加入 Keil，否则会再次出现 `lv_image_dsc_t`、`LV_COLOR_FORMAT_I8` 等 LVGL 9 类型错误。

## LVGL 显示刷新

`UserLib/Lvgl/porting/lv_port_disp.c` 支持 16 位和 32 位色深：

- 16 位时直接把 LVGL RGB565 数据按高字节、低字节顺序发送给 LCD。
- 32 位时把 ARGB8888 转换为 RGB565 后发送。
- 当前工程使用 16 位路径。

## 触摸

`UserLib/Lvgl/porting/lv_port_indev.c` 把 CST816 注册为 LVGL 指针设备。触摸坐标使用 CST816 原始 X/Y，LCD 控制器的 20 像素行偏移只由 `lcd.c` 处理，不能重复扣减。

## 最近构建结果

当前已恢复多页面导航：`ui_init()` 只创建并加载 `ui_Home`，其他页面由 `UI/ui_navigation.c` 在首次进入时按需创建。CST816 由 `TaskTouch` 独立采样，显示任务消费触摸坐标快照和滑动手势，所有 LVGL 操作仍只在 `TaskDisplay` 中执行。

```text
0 Error(s), 22 Warning(s)
Code=131132 RO-data=216424 RW-data=868 ZI-data=83428
Total ROM Size=348432 bytes (340.27 KiB)
```

FreeRTOS 堆当前为 24 KB，触摸任务栈为 512 words，显示任务栈为 2048 words。上板仍需验证页面切换、手势方向和连续切换后的稳定性。

## SquareLine 后续重新导出

1. 保持目标为 LVGL 8.3.11、16 位色深。
2. 覆盖 `UI/` 后确认 `UI/ui.h` 中的 `LV_IMG_DECLARE()` 与图片文件一致。
3. 尽量在 SquareLine 导出时就选择 Indexed 8-bit；如果重新导出为 True Color Alpha，需要重新转换。
4. 默认字体已切换到 `ui_font_Cn16`，工程不再编译或链接 Montserrat 等内置字体。
5. Keil 中只编译实际被 `ui.h` 声明的图片。
6. 重新编译并检查链接结果。

实机显示颜色、触摸方向、手势方向和刷新性能仍需在硬件连接后验证。