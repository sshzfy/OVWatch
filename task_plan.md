# Task Plan: OV-Watch 基础显示复刻

## Goal
在 STM32F411CEU6 上完成 ST7789 + SPI/DMA + 背光 + LVGL 的最小手表显示版本，为后续 RTC、输入、传感器和算法预留接口。

## Current Phase
Phase 1: 硬件与参考工程调研（已完成）；下一步进入 Phase 2 CubeMX 基线配置。

## Phases

### Phase 1: 需求与调研
- [x] 确认用户范围：基础显示优先，暂不实现心率和运动算法
- [x] 检查参考工程 .ioc、LCD/LVGL/触摸/任务代码
- [x] 核对 OV-Watch V2.4 Core/Back 原理图并建立引脚表
- [x] 记录关键引脚、时钟、DMA 和内存配置
- **Status:** complete

### Phase 2: CubeMX 基线
- [ ] 初始化 Git 和文档基线
- [ ] 配置时钟、SPI1、DMA、TIM3、LCD GPIO、PA3 电源保持
- [ ] 编译、烧录、验证波形和背光
- **Status:** pending

### Phase 3: 裸机 LCD 驱动
- [ ] 移植 ST7789 初始化
- [ ] 实现纯色、边框和坐标自检
- [ ] 实现 DMA 区域刷新
- **Status:** pending

### Phase 4: LVGL 与最小 UI
- [ ] 移植 LVGL 8.2 显示层
- [ ] 完成最小主页
- [ ] 接入 RTC 时间
- **Status:** pending

### Phase 5: 输入与 RTOS
- [ ] 按键、触摸和页面栈
- [ ] 引入 FreeRTOS 并拆分任务
- [ ] 完成 30 分钟稳定性测试
- **Status:** pending

### Phase 6: 后续扩展
- [ ] 传感器 BSP
- [ ] 心率/运动算法独立计划
- [ ] 蓝牙/IAP/低功耗/看门狗
- **Status:** pending

## Key Questions
1. 最终使用 STM32CubeIDE 还是 Keil MDK-ARM？（当前工程是 CubeIDE/GCC 骨架）
2. 是否保留原工程的 Bootloader/IAP 分区，还是一期直接烧录 APP？
3. 是否需要在基础显示版本中就启用外部看门狗 TPS3823？

## Decisions Made
| Decision | Rationale |
|---|---|
| 先裸机点亮 LCD，再移植 LVGL，最后引入 FreeRTOS | 分开排查显示、GUI 和 RTOS 问题 |
| SPI1 初始 12.5 Mbit/s，稳定后升到 50 Mbit/s | 先保证信号完整性，再追求刷新率 |
| 240x280 竖屏，Y offset 20 | 与参考工程和面板可见区域一致 |
| 首版 LVGL 使用 16-bit RGB565、单缓冲、24 KB heap | 降低首次移植的内存和 DMA 复杂度 |
| 使用 HSI，不启用 HSE | 原理图确认 PH0/PH1 未连接外部高速晶振 |
| 触摸只轮询，不配置 EXTI | 原理图确认 TP_INT 未接 MCU |
| PA3 尽早输出高电平 | 维持 TPS63020 供电，防止松键掉电 |
| 传感器和算法只保留接口 | 避免复杂算法阻塞基础显示目标 |

## Errors Encountered
| Error | Attempt | Resolution |
|---|---|---|
| PowerShell 工具调用时误用 `bash` 导致 Get-Content 命令失败 | 1 | 统一改用 `powershell` shell |
| 读取不存在的 `Touch.h` | 1 | 改读实际文件 `CST816.h`/`CST816.c` |

## Notes
- 详细执行计划：`docs/superpowers/plans/2026-11-16-ov-watch-basic-display.md`
- 每个阶段都必须有硬件验收结果后才能勾选完成。




