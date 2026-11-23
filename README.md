# MTG × BlockFlow

维语言（Wei）的原生工具链，由两部分组成：

- **MTG**（Module Target Generator）把 `.wei` 源文件直接编译成 x86-64 机器码，
  产出 Windows PE32+ 或 Linux ELF64 可执行文件。不依赖虚拟机、解释器或 LLVM。
- **BlockFlow** 是配套的 Qt 6 桌面 IDE，提供 VS Code 风格的编辑、项目管理与
  源码级**模拟**调试界面（MTG 是 AOT 编译器，没有调试协议）。

[GNU GPLv3](LICENSE) · 语言参考：[wei-reference.mdx](doc/wei-reference.mdx) ·
路线图：[BEYOND-RUST.md](BEYOND-RUST.md) · 变更记录：[CHANGELOG.md](CHANGELOG.md)

---

## 目录

- [特性](#特性)
- [快速开始](#快速开始)
- [语言速览](#语言速览)
- [诊断与错误码](#诊断与错误码)
- [编译流程](#编译流程)
- [BlockFlow IDE](#blockflow-ide)
- [安装与构建](#安装与构建)
- [子集自举](#子集自举)
- [项目结构](#项目结构)
- [贡献与许可证](#贡献与许可证)

---

## 特性

- 单文件 C++ 实现（`src/main.cpp`）：词法、语法、类型检查、优化与机器码生成一体。
- 三种源码方言：`wei27`（默认）、中文、文言，在词法分析前统一改写为 wei27。
- 编译期优化：等差/平方和等循环闭式解、常量与泛型求值；可选实验性 IR 后端。
- `Result` + `?`：错误是数据，`?` 的传播链在编译期写进生成物，出错时逐层打印。
- 富诊断：错误码、精确行列、来源文件、修复预判、失败阶段与重跑命令。
- 内建任意精度整数、128 位宽算术、模块/部件、数组、元组、模式匹配等语言特性。
- Windows x64 与 Linux x64 双目标；同源码可复现构建（MinGW 链接参数已关闭时间戳）。

> `-ir` 与 `-wide` 属于实验特性；生产代码请优先使用默认的 64 位路径。

---

## 快速开始

### 第一个程序

新建 `hello.wei`：

```wei
create.mod Main::main() {
    do.emit::"Hello, World!";
}
```

编译并运行：

```bat
mtg build hello.wei -o hello.exe
.\hello.exe
```

Linux 下：

```bash
mtg build hello.wei -o hello
./hello
```

省略 `-o` 时，输出与源文件同名（Windows 自动补 `.exe`）。下文用 `mtg`
表示编译器；Windows 若未加入 `PATH`，请写 `.\mtg.exe`。

### 命令行

```text
mtg build <文件.wei> [选项]
```

| 选项 | 说明 |
| --- | --- |
| `-o <文件>` | 输出路径；省略则与源文件同名（Windows 补 `.exe`） |
| `-std:<风格>` | `wei27` / `wei` / `default`（默认）、`zh` / `cn` / `chinese` / `中文`、`wenyan` / `classical` / `文言` |
| `-target <平台>` | `win64` 或 `linux64`，默认当前平台 |
| `-emit-norm:<文件>` | 导出方言改写后的 wei27 源码 |
| `-no-opt` | 关闭编译期优化 |
| `-ir` / `-no-ir` | 开关实验性 IR 后端（默认关闭） |
| `-wide` | 128 位宽算术（实验性） |
| `-g` | 生成调试信息 |
| `-check=<等级>` | `none` / `min` / `standard`（默认）/ `full` |
| `-no-error-trace` / `-error-trace` | 关闭 / 开启 `?` 传播站点打印（默认开启） |
| `--verbose` | 实时打印 8 个编译阶段的进度 |
| `-no-color` / `-color` | 强制关闭 / 开启彩色诊断（默认按终端判断） |

源文件必须是第一个参数，选项写在它之后。`mtg build -o out.exe hello.wei`
会直接报用法错误，而不是把 `-o` 当成打不开的文件。`-target` 只接受
`win64` / `linux64`（大小写不敏感），拼错会报错退出 2，不会静默回退到 `win64`。

其他子命令：

| 命令 | 说明 |
| --- | --- |
| `mtg --help` / `-h` / `help` | 打印完整命令行用法 |
| `mtg --version` | 版本、方言、目标与后端信息 |
| `mtg --pipeline` | 打印编译流程与各步骤职责 |
| `mtg --list-codes` | 列出全部内置错误码 |
| `mtg explain <错误码>` | 查看错误码的中英说明与可编译的修复示例 |
| `mtg precompile <文件.wei>` | 把库预编译成 `.mod` 模块接口 |

Windows 控制台里输入 `-std:中文` 若出现乱码，改用等价的 `-std:zh`。诊断颜色只在
真实终端生效，重定向到管道/文件时自动降级为纯文本，也可用 `NO_COLOR=1` 关闭。

---

## 语言速览

完整语法见 [维语言参考手册](doc/wei-reference.mdx)。下面只展示最常用的写法。

### 变量、循环与数组

`for <i>;` 自动创建循环变量 `i`，默认初值为 `1`；数组下标从 `0` 开始。
`do.emit::` 的每个输出值单独占一行：

```wei
create.mod Main::main() {
    create.int n = 5;
    create.int squares[5];

    for <i>; i <= n; i++ {
        squares[i - 1] = i * i;
    }
    for <i>; i <= n; i++ {
        do.emit::squares[i - 1];
    }
}
```

上面的程序依次输出 `1` `4` `9` `16` `25`。想额外空一行，写换行标记
`outlb` / `newline`（中文方言为 `换行`）：

```wei
do.emit::"A"::outlb::"B";   // A / 空行 / B
```

### 输入与暂停

`do.recv::x;` 从标准输入读取一个 64 位整数，空白分隔，支持一次粘贴多个数、
负数、管道和文件重定向；到文件末尾读到 `0`。`do.pause;` 等待一次按键，
等价于 Cmd 的 `pause`，也可写 `do.pause::"自定义提示语！";`。

```wei
create.mod Main::main() {
    create.int a = 0;
    create.int b = 0;
    do.recv::a;      // 输入：41 1
    do.recv::b;
    do.emit::a + b;  // 42
    do.pause;
}
```

### 模块与部件

`part` 定义模块内的常量成员，通过 `模块>部件.成员` 访问：

```wei
create.mod Demo {
    part calc {
        int base = 40;
        int extra = 2;
    }
}

create.mod Main::main() {
    do.emit::Demo>calc.base;    // 40
    do.emit::Demo>calc.extra;   // 2
}
```

### 三种方言

同一个程序可以用中文关键字书写，编译时加 `-std:zh`：

```wei
创建.模块 Main::main() {
    创建.整型 n = 3;
    输出 "你好，维语言！";
    输出 n;
}
```

文言方言加 `-std:wenyan`（外层仍用 `create.mod` 声明入口）：

```wei
create.mod Main::main() {
    吾有一數 曰甲。其值為十。書之甲。
}
```

仓库里的 [saolei.wenyan.wei](saolei.wenyan.wei) 是一个用文言写成的可玩扫雷：
九道棋盘、十枚雷、首击必安，输入 `1` 发土、`2` 树旗、`4` 新局、`0` 退出。

```bat
.\mtg.exe build saolei.wenyan.wei -std:wenyan -o saolei.exe
.\saolei.exe
```

### `Result` 与错误传播链

`.Result` 表示函数返回显式错误：返回值 `>= 0` 为 `Ok`，`< 0` 为
`Err(-错误码)`；`?` 把 `Err` 沿调用栈向上传播。`?` 只能出现在返回
`.Result` 的函数中，否则报 `E0277`。

```wei
create.mod Math::div(int a, int b).Result {
    if (b == 0) { return -7; }
    return a / b;
}

create.mod Main::main().Result {
    create.int v = Math::div(20, 0)?;
    do.emit::v;
    return 0;
}
```

编译期会把每个 `?` 的文件、行列、所在函数与被调函数写进生成物，运行时
由内向外打印：

```text
[错误传播] trace.wei:7:35   Math::safe   Math::div()?
[错误传播] trace.wei:12:37  Main::main   Math::safe()?
```

入口的 `?` 触发时以错误码绝对值结束进程（上例退出码 `7`），错误不会被静默
吞掉。加 `-no-error-trace` 可关闭站点打印，此时不注入任何额外指令。

### 任意精度整数

`bigint` 是编译器内建类型（别名 `巨数` / `大整数`），无需 `import`，支持
`+ - * / %`、一元负号、与 64 位整数的混合运算和十进制输出：

```wei
create.mod Main::main() {
    create.bigint a = 1;
    create.int i = 0;
    while (i < 200) {
        a = a * 2;
        i = i + 1;
    }
    do.emit::a;                 // 2^200，61 位十进制
    do.emit::a / 1000000007;    // 商
    do.emit::a % 1000000007;    // 余
}
```

运行时使用位置无关的机器码与 32 MiB arena；`100!` 与 Python 的
`math.factorial(100)` 已逐位比对。位数有上界且追求速度时用 `-wide`，
需要突破 128 位时用内建 `bigint`。

---

## 诊断与错误码

一条诊断回答四个问题：错在哪、来自哪个文件、停在哪一步、接下来怎么改。
例如非 `Result` 函数里使用 `?`：

```text
error[E0277]: '?' 只能在返回 Result 的函数中使用
  --> e0277.wei:7:36
   = 来源: H:\mtg\e0277.wei  (主源文件, 共 9 行)
   |
 7 |     create.int v = Math::div(10, 2)?;
   |                                    ^ 这个 '?' 无处传播错误
   = help: 把当前函数改为返回 .Result，或显式判断返回值是否 < 0
   = 预判: 把返回类型改成 .Result，或去掉 '?' 并显式处理 Err
   = 阶段: 类型与可见性 [6/8] - 类型推导、export 判定、Result 约束
   = 流程: 读取源文件 -> ... -> [类型与可见性] -> 代码生成 -> 封装写盘
   = 继续: 修好后重新执行 mtg build e0277.wei；完整流程见 mtg --pipeline
```

- **精确标注**：`^` 按 CJK 显示宽度对齐；拼错标识符时按编辑距离给出候选
  （例如 `coumt` 会提示 `count`）。
- **多文件来源**：显示绝对路径、总行数，并区分主源文件与导入模块。
- **离线手册**：14 条中英双语错误码编在编译器里，含成因、最小复现与修复片段。

```bash
mtg --list-codes
mtg explain E0277       # 等价于 mtg --explain E0277
```

---

## 编译流程

一次 `mtg build` 依次执行 8 步，`mtg --pipeline` 可查看每步职责与相关选项：

```text
[1/8] 读取源文件      .wei → 字节流，记录 import 查找目录
[2/8] 方言改写        中文 / 文言 → wei27（-emit-norm 可导出）
[3/8] 词法分析        字符流 → token 流
[4/8] 语法分析        token 流 → AST
[5/8] 单态化求值      泛型实例化、编译期确定性循环折叠
[6/8] 类型与可见性    类型推导、export 判定、Result 约束
[7/8] 代码生成        AST → x86-64 机器码，注入 '?' 传播站点
[8/8] 封装写盘        PE32+ / ELF64 头、重定位、导入表
```

构建时加 `--verbose` 可实时看到阶段进度；出错时诊断会自动带上「来源 / 阶段 /
流程 / 继续」四行。

---

## BlockFlow IDE

[`qt-ide/`](qt-ide/) 是维语言的 Qt 6 Widgets IDE，产物为 `BlockFlow.exe`。
界面采用紧凑的 VS Code 风格：标题栏、顶部菜单与图标工具、纯图标活动栏、
资源管理器 / 运行调试侧边栏、可关闭标签页、底部多用途面板与状态条。
窗口无边框，支持拖拽边缘缩放与双击标题栏最大化；高 DPI 按设备像素比
渲染 SVG 图标，圆角使用 DWM 原生接口。

编辑与调试能力：

- 缩进线、Tab / Shift+Tab 缩进与反缩进、自动缩进、`Ctrl+/` 注释、
  `Ctrl+Space` 补全、语法高亮。
- 断点（`F2` 或点击行号槽）、继续（`F6`）、单步跳过 / 步入 / 步出
  （`F10` / `F11` / `Shift+F11`）、停止（`Shift+F5`）。
- 变量表、调用栈、断点列表、调试控制台，以及「规范化源码 / 错误码手册 /
  编译流程」等面板。
- 启动时静默探测编译器（QSettings → `WEI_MTG` → 内置路径 → exe 上级目录
  → `H:/mtg`），**不弹任何模态对话框**；找不到时在状态栏提示，可在
  「编译选项」中主动设置路径。

> MTG 是 AOT 编译器，没有调试协议。BlockFlow 的断点与单步是**源码级模拟
> 调试**，界面中已如实标注，不应理解为运行中的进程被真实暂停。

构建（Windows，Qt 6.10.1 / MinGW 13.1 / Ninja）：

```bat
qt-ide\build.bat
```

脚本默认从 `G:\Qt\6.10.1\mingw_64` 读取 Qt，其他安装位置请修改
[`qt-ide/build.bat`](qt-ide/build.bat) 顶部的路径；产物为
`qt-ide/build/BlockFlow.exe`，并由 `windeployqt` 部署运行所需 DLL。
CMake 还会构建 `WeiCoreTest`、`WeiDebuggerTest`、`BlockFlowSmoke` 三个测试程序。

---

## 安装与构建

### npm 分发包

公共 npm 包 `@wei-foundation/mtg` 提供 `mtg` 命令，参数与本地编译器一致；
包版本以 [package.json](package.json) 为准（当前 `0.9.7`），发布工作流见
[`.github/workflows/`](.github/workflows/)。

```bash
npm install -g @wei-foundation/mtg
mtg --version
mtg build hello.wei -o hello.exe
```

包内预编译二进制为 Windows x64；Linux x64 或使用最新源码时，请从源码构建。

### 从源码构建编译器

需要支持 C++26 的 GCC 或 Clang（已在 MinGW-w64 GCC 15.2.0 验证），建议 `-O3`。

```bash
# Linux
make

# Windows (MinGW-w64)
mingw32-make
# 或
build.bat
```

手动编译：

```bash
g++ -std=c++26 -O3 -o mtg src/main.cpp          # Linux
g++ -std=c++26 -O3 -o mtg.exe src\main.cpp      # Windows
```

验证与冒烟测试：

```bash
make check        # 构建并打印版本
make cli-check    # python tests/cli_smoke.py：帮助、参数校验与目标平台
make clean        # 清理构建产物
```

Windows 下把 `make` 换成 `mingw32-make`。

---

## 子集自举

仓库正在用 Wei 语言实现一个可自编译的编译器子集：

```text
mtg.exe（stage0）→ bootstrap.exe（stage1）→ bootstrap2.exe（stage2）
→ bootstrap3.exe；要求 bootstrap2 与 bootstrap3 字节级一致
```

- 冻结规格：[src/BOOTSTRAP.md](src/BOOTSTRAP.md)
- stage1 源码：[src/bootstrap.wei](src/bootstrap.wei)

当前覆盖 `Main::main`、整数/字符串变量、赋值、算术、比较、`do.emit::`、
`if` / `while`、函数调用、一维定长数组与 Windows x64 PE，以及一组底层内建函数。
模块/部件全局状态、元组、模式匹配、IR、优化器、Linux ELF 与中文/文言方言
不在本阶段范围内。

手工验证 fixpoint：

```bat
.\mtg.exe build src\bootstrap.wei -o bootstrap.exe
.\bootstrap.exe build src\bootstrap.wei -o bootstrap2.exe
.\bootstrap2.exe build src\bootstrap.wei -o bootstrap3.exe
```

**现状**：自举尚未闭环，`bootstrap2` 与 `bootstrap3` 的字节级一致仍未达成；
此前的语义验收脚本已移出工作区，历史结果见
[CHANGELOG 的 Known Issues](CHANGELOG.md)。

---

## 项目结构

```text
src/main.cpp                     MTG 编译器实现：前端、诊断、优化、机器码生成
src/spec.h                       编译器内部规格声明
src/birt/                        内建 bigint 运行时的 C 源码、汇编 inc 与探针
src/BOOTSTRAP.md                 子集自举冻结规格
src/bootstrap.wei                stage1 自举编译器源码
qt-ide/                          BlockFlow IDE（Qt 6 / CMake / Ninja）
qt-ide/src/                      编辑器、编译器集成、调试器、高 DPI 与图标
qt-ide/tests/                    核心、调试器与冒烟测试
doc/wei-reference.mdx            维语言语法参考手册（源文件）
doc/*.pdf                        参考手册的中文/双语/英文排版版本
tests/cli_smoke.py               CLI 冒烟测试（make cli-check）
ironresponsebench-d324-2026/      IRB 一致性测试集与结果
vendor/mtg.exe                   Windows x64 预编译编译器
saolei.wenyan.wei                文言文扫雷示例
package.json                     npm 包定义
Makefile / build.bat             编译器构建脚本
.github/workflows/               发布到 npmjs.com 与 GitHub Packages
BEYOND-RUST.md                   超越 Rust 计划：六项可证伪指标与 P0–P5 路线
CHANGELOG.md                     更新日志与已知问题
LICENSE                          GNU GPLv3 完整协议文本
```

---

## 贡献与许可证

欢迎通过 Issue 反馈问题或提交 Pull Request。提交前请阅读
[贡献指南](CONTRIBUTING.md)、[行为准则](CODE_OF_CONDUCT.md)；安全问题按
[安全策略](SECURITY.md) 私下报告。

本项目采用 [GNU GPLv3](LICENSE) 授权，完整协议文本见仓库根目录的
[`LICENSE`](LICENSE)。
