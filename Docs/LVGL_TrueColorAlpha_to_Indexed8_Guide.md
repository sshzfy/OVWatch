## 基本用法

以下命令均在工程根目录执行：

```powershell
cd D:\Code\Keil\Project3_OVWatch
```

### 只检查是否可转换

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

### 生成新的索引色文件

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c
```

默认输出：

```text
UI\images\foo_indexed8.c
```

输出文件中的变量名不变，不要同时把原文件和 `_indexed8.c` 加入编译，否则会出现重复符号。

### 指定输出文件

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c -o .\UI\images\foo_indexed.c
```

如果目标文件已存在，需要加 `--force`：

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --force
```

### 原地转换并备份原文件

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --in-place --backup
```

原文件会备份为：

```text
UI\images\foo.c.bak
```

确认转换结果无误后再删除备份。

### LV_COLOR_16_SWAP=1

```powershell
python .\Docs\lvgl_tc_alpha_to_indexed8.py .\UI\images\foo.c --swap
```