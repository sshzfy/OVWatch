# LVGL True Color Alpha 转 Indexed 8-bit 使用指南

> 转换脚本：`Docs/lvgl_tc_alpha_to_indexed8.py`
>
> 适用工程：LVGL 8.3、`LV_COLOR_DEPTH=16`
>
> 脚本只使用 Python 标准库，建议 Python 3.10 或更高版本。

## 1. 转换目标

把 SquareLine Studio 生成的：

```c
.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA
```

无损转换为：

```c
.header.cf = LV_IMG_CF_INDEXED_8BIT
```

转换后图片数组、变量名和 `lv_img_dsc_t` 名称保持不变，业务代码中的 `LV_IMG_DECLARE()` 和 `lv_img_set_src()` 无需修改。

## 2. 适用条件

脚本支持同时满足以下条件的 C 图片文件：

1. `LV_COLOR_DEPTH=16`；
2. 当前格式为 `LV_IMG_CF_TRUE_COLOR_ALPHA`；
3. 一个 C 文件只包含一个 `lv_img_dsc_t` 和一个图片数组；
4. 图片实际不同的 RGBA 颜色不超过 256 种；
5. 每个像素为 3 字节：RGB565 低字节、RGB565 高字节、Alpha。

当 `LV_COLOR_16_SWAP=1` 时，需要使用 `--swap` 参数。当前 OV-Watch 工程使用：

```c
#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 0
```

因此默认不加 `--swap`。

脚本不做有损量化。超过 256 种 RGBA 颜色时会直接报错，不会生成颜色失真的文件。

脚本会按标准 LVGL 图片 C 文件结构重写输出文件，只保留文件头注释、#include、图片数组和 lv_img_dsc_t。不要在同一个图片 C 文件中放置业务代码或其他需要保留的自定义内容。

## 3. 转换原理

### 3.1 读取元数据

脚本从 `lv_img_dsc_t` 中读取：

- 描述符名称；
- `.header.w`；
- `.header.h`；
- `.header.cf`；
- `.data` 对应的图片数组名称。

并检查数组长度是否等于：

```text
width × height × 3
```

### 3.2 还原 RGBA 像素

16 位 RGB565 按以下公式扩展为 8 位 RGB：

```text
R8 = (R5 × 255 + 15) / 31
G8 = (G6 × 255 + 31) / 63
B8 = (B5 × 255 + 15) / 31
```

Alpha 字节直接保留，因此抗锯齿边缘和半透明像素不会被破坏。

### 3.3 生成调色板

脚本按所有唯一 RGBA 颜色建立索引：

- 最多允许 256 个调色板表项；
- 如果存在透明黑 `(0,0,0,0)`，会放到索引 0；
- 如果不存在透明黑，索引 0 使用图片实际出现的第一个颜色；
- 未使用的调色板表项填充为 0。

`LV_IMG_CF_INDEXED_8BIT` 的数据布局为：

```text
1024 字节 Palette（256 项 × 4 字节 BGRA）
+ width × height 字节像素索引
```

Palette 每项字节顺序为：

```text
Blue, Green, Red, Alpha
```

### 3.4 自动回读校验

写入文件前，脚本会按 LVGL 的 Indexed 8-bit 布局重新解码图片，并和原 RGBA 像素逐像素比较：

- 完全一致：允许写入；
- 出现任何差异：拒绝写入。

因此该脚本提供的转换是无损的，不是近似调色板量化。

## 4. 基本用法

以下命令均在工程根目录执行：

```powershell
cd D:\Code\Keil\Project3_OVWatch
```

### 4.1 只检查是否可转换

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

### 4.2 生成新的索引色文件

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c
```

默认输出：

```text
UI\images\foo_indexed8.c
```

输出文件中的变量名不变，不要同时把原文件和 `_indexed8.c` 加入编译，否则会出现重复符号。

### 4.3 指定输出文件

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c -o .\UI\images\foo_indexed.c
```

如果目标文件已存在，需要加 `--force`：

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --force
```

### 4.4 原地转换并备份原文件

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --in-place --backup
```

原文件会备份为：

```text
UI\images\foo.c.bak
```

确认转换结果无误后再删除备份。

### 4.5 LV_COLOR_16_SWAP=1

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --swap
```

## 5. 推荐操作流程

1. 确认图片格式为 `LV_IMG_CF_TRUE_COLOR_ALPHA`。
2. 运行 `--check`，确认颜色数不超过 256。
3. 生成 `_indexed8.c` 新文件。
4. 对比转换后的 C 文件，确认宽高、数组名和描述符名不变。
5. 用转换文件替换原文件，或直接使用 `--in-place --backup`。
6. 如果新增了变量名，需要在 `UI/ui.h` 中补充 `LV_IMG_DECLARE()`。
7. 将图片 C 文件加入 Keil、`UI/CMakeLists.txt` 和 `UI/filelist.txt`。
8. 编译并烧录，确认显示和透明边缘正常。

## 6. 内存占用说明

True Color Alpha 数据大小：

```text
width × height × 3 字节
```

Indexed 8-bit 数据大小：

```text
1024 字节 Palette + width × height 字节
```

因此：

- 25×25 图片：1875 字节 → 1649 字节，节省 226 字节；
- 小于约 512 像素的图片，Palette 开销可能导致 Indexed 8-bit 反而更大；
- 转换前应结合图片大小判断是否值得改成索引色。

## 7. 常见错误

| 提示 | 原因 | 处理 |
|---|---|---|
| `Only LV_IMG_CF_TRUE_COLOR_ALPHA is supported` | 输入不是 True Color Alpha | 确认图片格式 |
| `array length mismatch` | 宽高与实际数组长度不符 | 检查 LVGL 位深和图片数组 |
| `more than 256 colors` | 实际 RGBA 颜色超过 256 种 | 减少颜色或先做有损量化 |
| `must contain exactly one lv_img_dsc_t` | 一个 C 文件包含多个图片 | 拆分为单图片文件后再转换 |
| `output exists` | 输出文件已存在 | 使用 `--force` 或换输出名 |

## 8. 回归测试

脚本测试位于：

```text
Tests\lvgl_image\
```

运行：

```powershell
.\Tests\lvgl_image\run_tests.ps1
```

测试覆盖：

- 像素无损转换；
- 恰好 256 色；
- 超过 256 色拒绝转换；
- RGB565 字节交换；
- 数组长度错误；
- 多图片文件拒绝处理；
- `--check` 不写文件；
- 默认输出和 `--force`；
- 原地转换备份。

## 9. SquareLine 重新导出注意事项

SquareLine 重新导出可能会：

- 将图片恢复为 `LV_IMG_CF_TRUE_COLOR_ALPHA`；
- 覆盖手写的 `main` 图片文件；
- 覆盖 `ui.h` 中的 `LV_IMG_DECLARE()`；
- 从 `CMakeLists.txt` 或 `filelist.txt` 删除新增图片。

重新导出后应重新运行本脚本，并检查以上文件是否仍包含对应图片声明和构建条目。
