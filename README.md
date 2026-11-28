# 案板忍者 · 切菜大作战

一个用 **C 语言 + Win32 GDI** 编写的休闲砍切类小游戏，类似「水果忍者」，但场景换成了厨房案板：玩家操作一把菜刀，切天上掉下来的蔬菜得分，切到调料扣分，90 秒内拿到目标分数后，页面底部的锅会点火出锅。

## 项目文件

| 文件 | 说明 |
| --- | --- |
| `cut_board_ninja.c` | 全部游戏源码，单文件，约 1200 行，无第三方运行库依赖 |
| `README.md` | 本说明文件 |

## 编译命令

### 方式一：MinGW-w64 / GCC（推荐）

在项目目录下执行：

```bash
gcc cut_board_ninja.c -o cut_board_ninja.exe -mwindows -luser32 -lgdi32 -lkernel32 -lm
```

### 方式二：Zig 自带的 C 编译器

```bash
zig cc -target x86_64-windows-gnu -O2 cut_board_ninja.c -o cut_board_ninja.exe \
  -Wl,--subsystem,windows -luser32 -lgdi32 -lkernel32 -lm
```

### 方式三：MSVC（Visual Studio 开发者命令提示符）

```bat
cl cut_board_ninja.c /Fe:cut_board_ninja.exe /SUBSYSTEM:WINDOWS user32.lib gdi32.lib kernel32.lib
```

> 程序是 Windows 桌面程序（窗口子系统），编译后不会在控制台输出内容。

## 运行

直接双击生成的 `cut_board_ninja.exe`，或在命令行执行：

```bash
cut_board_ninja.exe
```

## 操作说明

- **按住鼠标左键并挥动**：菜刀跟随鼠标移动，刀刃扫过的物体会被切开
- **R**：重新开始一局
- **ESC**：退出游戏
- 切中蔬菜会显示得分与切开的果肉，切中调料会出现红色减分提示
- 蔬菜掉到锅边没有被切到会扣 1 条命，漏掉 3 条命或 90 秒未达标即失败

## 计分规则

| 类别 | 道具 | 分数 |
| --- | --- | --- |
| 蔬菜 | 蘑菇 | +8 |
| 蔬菜 | 番茄 | +10 |
| 蔬菜 | 青椒 | +14 |
| 蔬菜 | 胡萝卜 | +15 |
| 蔬菜 | 茄子 | +18 |
| 蔬菜 | 玉米 | +20 |
| 蔬菜 | 稀有金菜（约 4.5% 概率） | +50 |
| 调料 | 盐 / 胡椒 | -15 |
| 调料 | 辣椒粉 / 香醋 | -20 |
| 调料 | 酱油 | -25 |

- 0.43 秒内连续切中触发连击，倍率最高 **5 倍**
- 通关目标：**500 分**，达标后底部灶火点燃，显示「通关！灶火已点燃」

## 随机性

掉落类型、位置、初速度、旋转速度、风向、每次同时掉落的数量均为随机；调料约占 27%，金菜约 4.5%，每局体验不同。

## 技术实现

- 单文件 C，Win32 API 创建窗口与消息循环
- GDI 双缓冲绘制，避免闪烁
- 鼠标拖拽线段与圆形做距离检测，判定是否被刀刃切中
- `SetWorldTransform` 实现蔬菜与菜刀的旋转绘制
- 粒子、飘字、刀光拖尾、锅火与蒸汽动画

## 提交记录

仓库至少包含一次初始提交：`Add Cutting Board Ninja C game source`。
