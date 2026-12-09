# MTG × BlockFlow

**维语言（Wei）的原生工具链。** MTG（Module Target Generator）把 `.wei` 源码直接
编译成 x86-64 机器码，产出 Windows PE32+ 或 Linux ELF64 可执行文件；BlockFlow 是
配套的 Qt 6 桌面 IDE。

编译器不依赖虚拟机、解释器或 LLVM：读取、方言改写、词法、语法、单态化、类型检查、
优化与机器码生成全部在单文件 [`src/main.cpp`](src/main.cpp)（约 4.6 万行 C++）内完成。

`GPL-3.0-only` · `C++26` · `Windows x64 / Linux x64` · npm `@wei-foundation/mtg` 0.9.7 ·
[更新日志](CHANGELOG.md)

```text
 hello.wei ──▶ MTG：8 个阶段，单文件实现 ──▶ hello.exe（PE32+ / ELF64）
                    │
                    └──▶ check / fmt / tokens / outline / lint / ranges / stats / trace
                         只读工具：不写回源码、不生成可执行文件
```

---

## 目录

- [快速开始](#快速开始)
- [文档地图](#文档地图)
- [语言速览](#语言速览)
- [工具链](#工具链)
- [诊断与错误码](#诊断与错误码)
- [编译流程](#编译流程)
- [性能](#性能)
- [BlockFlow IDE](#blockflow-ide)
- [构建与测试](#构建与测试)
- [自举现状](#自举现状)
- [项目结构](#项目结构)
- [贡献与许可证](#贡献与许可证)

---

## 快速开始

### 安装

三种方式任选其一：

```bash
# 1. npm 全局安装（包内含 Windows x64 预编译二进制）
npm install -g @wei-foundation/mtg

# 2. 直接使用仓库内的 Windows 预编译二进制
./vendor/mtg.exe --version

# 3. 从源码构建（需要支持 C++26 的 GCC / Clang）
make            # Linux
mingw32-make    # Windows（MinGW-w64），或运行 build.bat
```

> 源码构建出的编译器始终是最新版本；`vendor/` 与发布的二进制按发版节奏更新。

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

Linux 下输出文件不带 `.exe`，直接 `./hello`。省略 `-o` 时输出与源文件同名
（Windows 自动补 `.exe`）。下文用 `mtg` 表示编译器；Windows 未加入 `PATH` 时
请写 `.\mtg.exe`。

### 命令行

```text
mtg build <文件.wei> [选项]
```

| 选项 | 说明 |
| --- | --- |
| `-o <文件>` | 输出路径；省略则与源文件同名（Windows 补 `.exe`） |
| `-std:<风格>` | `wei27`（默认）/ `zh`、`cn`、`chinese`、`中文` / `wenyan`、`classical`、`文言` |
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

子命令：

| 命令 | 用途 | 关键选项 |
| --- | --- | --- |
| `mtg check <文件>` | 只做前端检查（读/改写/词法/语法/单态/类型），不产出文件 | `--json`、`-std:`、`-emit-norm:` |
| `mtg fmt <文件>` | 只调整空白的格式化器，不改字面量与注释 | `--check`、`-o`、`--write`、`--width=N` |
| `mtg tokens <文件>` | 词法可视化：逐 token 打印类型 / 文本 / 行列 | `--json`、`--stat` |
| `mtg outline <文件>` | 符号大纲：模块、函数签名、部件、全局、import | `--json` |
| `mtg lint <文件>` | 只读静态分析：25 条规则、源码内抑制、级别过滤 | `--list`、`--explain`、`--json`、`--stats` |
| `mtg ranges <文件>` | 编译期整数区间证明：溢出 / 除零 / 断言 | `--json`、`--widen=N`、`--list` |
| `mtg modules <文件>` | 模块体检：导入图、重复导入、别名冲突、未使用导入 | `--json`、`--strict`、`--list-rules`、`--explain CODE` |
| `mtg cfg <文件>` | 控制流图 / 支配分析：基本块、支配边界、SSA φ、自然循环、圈复杂度、调用图 SCC | `--json`、`--dot`、`--callgraph`、`--stats`、`--threshold=N` |
| `mtg stats <文件>` | 编译剖析：各阶段耗时、热点阶段、源码规模 | `--json` |
| `mtg trace <文件>` | 导出 Chrome Trace 时间轴，可在 Perfetto 中查看 | `-o` |
| `mtg explain <错误码>` | 查看错误码的中英说明与可编译的修复示例 | `--explain` |
| `mtg precompile <文件>` | 把库预编译成 `.mod` 模块接口 | `-o` |
| `mtg --pipeline` | 打印编译流程与各步骤职责 | — |
| `mtg --list-codes` | 列出全部内置错误码 | `--check` 自检 |
| `mtg --version` | 版本、方言、目标与后端信息 | — |

**行为约定：**

- 源文件必须是第一个参数，选项写在它之后；`mtg build -o out.exe hello.wei`
  直接报用法错误，不会把 `-o` 当成打不开的文件。
- 所有 build 参数经过白名单校验：拼错选项（如 `-oopt`）会报错退出 2 并给出最接近的
  登记项；`-o -g` 报缺值；`-target` 拼错不会静默回退到 `win64`。
- 退出码统一为 `0` 成功、`1` 源码/前端错误、`2` 命令行或 IO 错误，适合直接接 CI。
- `check` 与 `build` 共用同一条前端流水线，错误码、行列与建议完全一致；它拒绝
  `-o` / `-target` 等 build 专属选项，也不会写出任何可执行文件。
- `fmt` 幂等（`fmt fmt a.wei` 第二遍输出与第一遍一致），默认写 stdout，`--write`
  才就地写回；`--check` 只报告「第 N 行起需要格式化」并返回 1。
- `tokens` / `outline` 只走前几个阶段，不生成可执行文件，适合给 IDE 做高亮与大纲。
- 颜色只在真实终端生效，重定向到管道/文件时自动降级；也可用 `NO_COLOR=1` 关闭。
- Windows 控制台输入 `-std:中文` 若出现乱码，改用等价的 `-std:zh`。

---

## 文档地图

| 文档 | 内容 |
| --- | --- |
| [30 分钟上手](doc/wei-30min.md) | 从编译、循环、递归到 check / lint / ranges / stats，10 节可复制示例 |
| [语法参考手册](doc/wei-reference.mdx) | 完整语法与语义；仓库内另有中文 / 双语 / 英文 PDF 排版版 |
| [六语言对比](doc/language_comparison.md) | 20 项实测指标、逐项排名与加权结论（含可复现算法） |
| [超越 Rust 计划](BEYOND-RUST.md) | 六项可证伪指标与 P0–P5 路线，数据纪律见 §5 |
| [更新日志](CHANGELOG.md) | 版本变更、修复记录与已知问题 |
| [自举规格](src/BOOTSTRAP.md) | 用 Wei 重写编译器的冻结子集规格 |
| [示例集](doc/wei-examples/) | 60+ 个可运行 `.wei` 示例，`verify.js` 一键核对输出 |
| [贡献指南](CONTRIBUTING.md) · [行为准则](CODE_OF_CONDUCT.md) · [安全策略](SECURITY.md) | 参与方式与报告渠道 |

---

## 语言速览

| 能力 | 写法 |
| --- | --- |
| 入口 | `create.mod Main::main() { ... }` |
| 变量 / 数组 | `create.int n = 5;` · `create.int a[5];`（下标从 0 开始） |
| 输出 / 输入 / 暂停 | `do.emit::x;` · `do.recv::x;` · `do.pause;` |
| 计数循环 | `for <i>; i <= n; i++ { ... }`（自动建 `i`，初值 1） |
| 函数 / 泛型 | `create.mod Math::add(int a, int b) { ... }` · 值形参 `<N: int>` 参与编译期折叠 |
| 错误处理 | 返回 `.Result`，用 `?` 逐层传播，失败时打印完整调用链 |
| 大整数 | 内建 `bigint`（别名 `巨数` / `大整数`），无需 import |
| 模块与部件 | `part` 定义常量成员，`模块>部件.成员` 访问 |
| 方言 | 同一套语义可选 `wei27` / 中文 / 文言三种写法 |

### 变量、循环与数组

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

依次输出 `1` `4` `9` `16` `25`。需要空行时用换行标记
`outlb` / `newline`（中文方言为 `换行`）：

```wei
do.emit::"A"::outlb::"B";   // A / 空行 / B
```

`do.recv::x;` 从标准输入读取一个 64 位整数，空白分隔，支持一次粘贴多个数、
负数、管道与文件重定向，EOF 读到 `0`；`do.pause;` 等待一次按键，也可写
`do.pause::"自定义提示语！";`。

### 三种方言

同一个程序可以用中文关键字书写（`-std:zh`）：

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

仓库里的 [saolei.wenyan.wei](saolei.wenyan.wei) 是用文言写成的可玩扫雷：九道棋盘、
十枚雷、首击必安，输入 `1` 发土、`2` 树旗、`4` 新局、`0` 退出。

```bat
.\mtg.exe build saolei.wenyan.wei -std:wenyan -o saolei.exe
```

### `Result` 与错误传播链

`.Result` 表示函数显式返回错误：返回值 `>= 0` 为 `Ok`，`< 0` 为 `Err(-错误码)`；
`?` 把 `Err` 沿调用栈向上传播，只能出现在返回 `.Result` 的函数中，否则报 `E0277`。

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

编译期会把每个 `?` 的文件、行列、所在函数与被调函数写进生成物，运行时由内向外打印：

```text
[错误传播] trace.wei:7:35   Math::safe   Math::div()?
[错误传播] trace.wei:12:37  Main::main   Math::safe()?
```

入口的 `?` 触发时以错误码绝对值结束进程（上例退出码 `7`），错误不会被静默吞掉。
加 `-no-error-trace` 可关闭站点打印，此时不注入任何额外指令。

### 任意精度整数

`bigint` 是编译器内建类型，支持 `+ - * / %`、一元负号、与 64 位整数混合运算和
十进制输出，运行时使用位置无关机器码与 32 MiB arena：

```wei
create.mod Main::main() {
    create.bigint a = 1;
    create.int i = 0;
    while (i < 200) {
        a = a * 2;
        i = i + 1;
    }
    do.emit::a;                 // 2^200，61 位十进制
    do.emit::a % 1000000007;    // 取模
}
```

`100!` 已与 Python `math.factorial(100)` 逐位比对。位数有上界且追求速度时用
`-wide`，需要突破 128 位时用内建 `bigint`。

---

## 工具链

### 静态分析：`mtg lint`

只读的源码级分析器，位于编译器诊断的上一层：编译器负责「能不能编译」，lint 负责
「编译得过但很可能是 bug」。它不调用前端流水线、不写回文件、不生成产物，可在保存时
高频运行。内置 25 条规则（`W1001..W1025`），覆盖未使用局部/参数、变量遮蔽、不可达
代码、字面量除零、自比较、重复分支、条件内赋值、自赋值、浮点直接比较、重复字符串、
魔法数字、TODO 注释、行长/尾随空白/缩进/嵌套/函数长度、空语句、链式比较等。

```bash
mtg lint a.wei                  # 默认只让 error 级发现影响退出码
mtg lint a.wei --json           # IDE / CI 消费
mtg lint --list                 # 规则目录
mtg lint --explain W1004        # 单条规则说明
mtg lint --self-test            # 自检规则目录与引擎
```

`--fail-on-warning` / `--fail-on-note` 逐级收紧退出阈值，`--severity=warning|error`
过滤输出，`--enable=ID,ID` / `--disable=ID,ID` 精确开关规则；也可在源码旁的
`.mtglint` 或 `--config=<文件>` 里配置：

```ini
disable = W1016, W1024
max-line = 100
severity = warning
```

源码内用 `// mtg:ignore[W1001]` 抑制本行、`// mtg:ignore-next-line[W1004]` 抑制下一行、
`// mtg:ignore-file[W1016]` 抑制整个文件；抑制按规则 ID 精确生效，不会连带关掉同一行
的其它问题。

### 编译期整数范围证明：`mtg ranges`

只读的区间抽象解释引擎（`namespace wei_range`，内联在 `src/main.cpp`），把「整数溢出
只能运行时发现」前移为编译期证明：

```wei
x = 10;
assume(x >= 2);
y = 100 / x;                  // 除零：已证明安全
z = 9223372036854775807 + 1;  // R2001：可能溢出
```

支持赋值、`assume` / `assert`、`if/else`、`while`、`for` 与循环不动点（加宽 / 收窄），
用 `[-∞,+∞]` 表示「未知」而不是猜测。12 条规则（`R2001..R2012`）覆盖溢出、除零、
无法证明或必然失败的断言、不可达分支、移位越界、未初始化读取等，每条带行列、证据与
修复建议。

```bash
mtg ranges a.wei --json
mtg ranges --list
mtg ranges --explain=R2001
mtg ranges --self-test
```

退出码 `0` 无发现、`1` 有发现（可用 `--severity` / `--disable` 降噪）、`2` 参数错误。
它只证明数值性质，不替代 `mtg check` 的语法与类型检查。

### 控制流图与支配分析：`mtg cfg`

编译器基础层（`namespace wei::cfg`，内联在 `src/main.cpp`），把真实 AST 降低成
**基本块 + 带种类的边**（`seq` / `true` / `false` / `back` / `break` / `continue` /
`return`），在此之上计算支配集、直接支配者、后支配、支配边界与 SSA φ 候选：

```bash
mtg cfg a.wei                # 逐块文本报告 + 14 条 C1001..C1014 诊断
mtg cfg a.wei --json         # 图、df、phi、loop_depth 全部机器可读
mtg cfg a.wei --dot          # Graphviz DOT：dot -Tpng 直接出图
mtg cfg a.wei --callgraph    # 调用图：递归 SCC + 从 main 不可达的函数
mtg cfg --list-rules
mtg cfg --explain C1003
mtg cfg --self-test
```

- **圈复杂度**用 `V(G) = E - N + 2P`，且只在可达子图上计数 —— 全 `return` 的函数
  不会因出口块孤立而虚增复杂度。
- **自然循环**由回边（目标支配源）+ 支配关系识别，不用缩进猜测；循环嵌套深度按
  成员关系逐块累加，并列循环不会互相叠加。
- **支配边界 / φ** 采用 Cytron 迭代算法，是后续死代码删除、常量传播、循环不变量
  外提的共同骨架 —— 这些 pass 从此共享同一份控制流事实，不再各自扫 AST。
- 诊断覆盖不可达块（C1001）、不可规约控制流（C1002）、圈复杂度过高（C1003）、
  循环外 `break`/`continue`（C1004/C1005）、空函数体（C1006）、循环内返回（C1007）、
  恒真循环无出口（C1008）、嵌套过深（C1009/C1014）、多返回点（C1010）、不可达尾语句
  （C1011）、空循环体（C1012）、支配边界汇合密集（C1013）。

退出码 `0` 无 error、`1` 有 error、`2` 参数错误；`--strict` 让 note 也计入失败。

### 编译剖析：`mtg stats` 与 `mtg trace`

```bash
mtg stats a.wei              # 各阶段耗时、进入次数、热点阶段、源码规模
mtg stats a.wei --json
mtg trace a.wei -o trace.json  # 拖入 chrome://tracing 或 Perfetto 看时间轴
```

两者都不生成可执行文件，用来回答「编译慢在哪一步」。

---

## 诊断与错误码

一条诊断回答四个问题：错在哪、来自哪个文件、停在哪一步、接下来怎么改。例如非
`Result` 函数里使用 `?`：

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

- **精确标注**：`^` 按 CJK 显示宽度对齐；拼错标识符时按编辑距离给候选
  （`coumt` 提示 `count`）。
- **统一出口**：标识符、下标、赋值、函数调用四条路径一律 `E0425` 富诊断；候选按
  **局部变量 → 全局符号 → 内置函数 → 关键字** 分级取最近的，避免 `int` 这类短关键字
  抢走变量名建议，并写明候选来自哪一层。
- **多文件来源**：显示绝对路径、总行数，区分主源文件与导入模块。
- **类型与契约**：未知类型统一 `E0412`（拼错给候选，如 `boool` → `bool`）；`impl`
  签名检查统一 `E0413`，缺函数、签名不符、private 实现、重复 impl 与多目标歧义聚合
  在同一条诊断里，锚点落在出错的 `impl` 行。
- **离线手册**：22 条中英双语错误码编在编译器内，含成因、最小复现与修复片段，覆盖
  `E0000`、`E0004`、`E0412`、`E0413`、`E0425`、`E0502`、`E0503` 等实际发射码。

```bash
mtg --list-codes
mtg --list-codes --check   # 自检：发射码与手册是否一一对应
mtg explain E0277          # 等价于 mtg --explain E0277（大小写不敏感）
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

加 `--verbose` 可实时看到阶段进度；出错时诊断自动带上「来源 / 阶段 / 流程 / 继续」
四行。编译期优化包含等差/平方和等循环闭式解、常量与泛型求值；`-ir` 与 `-wide`
属于实验特性，生产代码请优先使用默认的 64 位路径。

---

## 性能

同一台机器（i7-8550U / Windows x64）上，以 `hello`、`sum`、`squares`、`result-chain`
四个用例对照 `rustc -O`：**冷编译时间约为 rustc 的 1/6 到 1/8，生成物体积约为
1/6.5**，四例输出逐字节一致。

| 用例 | MTG 冷编译 | rustc 冷编译 | 倍数 | MTG 体积 | rustc 体积 |
| --- | ---: | ---: | ---: | ---: | ---: |
| hello | 41.6 ms | 303.4 ms | ×7.3 | 19.0 KiB | 127.5 KiB |
| sum | 52.9 ms | 315.3 ms | ×6.0 | 19.5 KiB | 128.0 KiB |
| squares | 44.0 ms | 357.3 ms | ×8.1 | 19.5 KiB | 128.0 KiB |
| result-chain | 44.7 ms | 347.9 ms | ×7.8 | — | — |

> 这是**编译速度与产物大小**的对照，不是运行期性能排名；单机、5 次迭代取中位数，
> 结果随机器与 rustc 版本变化。复现：`node bench/compare.js`（结果写入
> `bench/RESULTS.*`，默认不入库）。完整的 20 项指标与可证伪标准见
> [BEYOND-RUST.md](BEYOND-RUST.md)。

---

## BlockFlow IDE

[`qt-ide/`](qt-ide/) 是维语言的 Qt 6 Widgets IDE，产物为 `BlockFlow.exe`，安装包为
`qt-ide/release/BlockFlow-1.0.0-setup.exe`。界面采用紧凑的 VS Code 风格：标题栏、
顶部菜单与图标工具、纯图标活动栏、资源管理器 / 运行调试侧边栏、可关闭标签页、
底部多用途面板与状态条。窗口无边框，支持拖拽边缘缩放与双击标题栏最大化；高 DPI
按设备像素比渲染 SVG 图标，圆角使用 DWM 原生接口。

编辑与调试：

- 缩进线、Tab / Shift+Tab 缩进与反缩进、自动缩进、`Ctrl+/` 注释、`Ctrl+Space`
  补全、语法高亮。
- 断点（`F2` 或点击行号槽）、继续（`F6`）、单步跳过 / 步入 / 步出（`F10` / `F11` /
  `Shift+F11`）、停止（`Shift+F5`）。
- 变量表、调用栈、断点列表、调试控制台，以及「规范化源码 / 错误码手册 / 编译流程」
  等面板。
- 启动时静默探测编译器（QSettings → `WEI_MTG` → 内置路径 → exe 上级目录 → `H:/mtg`），
  **不弹任何模态对话框**；找不到时只在状态栏提示，可在「编译选项」中主动设置路径。

> MTG 是 AOT 编译器，没有调试协议。BlockFlow 的断点与单步是**源码级模拟调试**，
> 界面中已如实标注，不应理解为运行中的进程被真实暂停。

构建（Windows，Qt 6.10.1 / MinGW 13.1 / Ninja）：

```bat
qt-ide\build.bat
```

脚本默认从 `G:\Qt\6.10.1\mingw_64` 读取 Qt，其他安装位置请修改
[`qt-ide/build.bat`](qt-ide/build.bat) 顶部的路径；产物为 `qt-ide/build/BlockFlow.exe`，
并由 `windeployqt` 部署运行所需 DLL。CMake 同时构建 `WeiCoreTest`、
`WeiDebuggerTest`、`BlockFlowSmoke` 三个测试程序。

---

## 构建与测试

### 编译器

需要支持 C++26 的 GCC 或 Clang（已在 MinGW-w64 GCC 15.2.0 验证），建议 `-O3`：

```bash
make                        # Linux
mingw32-make                # Windows（MinGW-w64）
build.bat                   # Windows 一键构建
```

手动编译：

```bash
g++ -std=c++26 -O3 -o mtg src/main.cpp          # Linux
g++ -std=c++26 -O3 -o mtg.exe src\main.cpp      # Windows
```

Windows 下链接参数带 `--no-insert-timestamp`，同源码可复现构建（字节一致）。

### 编译耗时：两级反馈环

`src/main.cpp` 是单文件（约 4.8 万行）。C++ 的翻译单元不可分割，改一行就要
重做解析 / 模板实例化 / RTL 展开 / 寄存器分配，因此**没有真正的增量编译**：
预编译头只覆盖到预处理（实测 1.3 秒），ccache 在单文件改动下必然全量失效。

实测 6 分 40 秒的全量构建里，前端（预处理 + 词法 + 语法 + 语义）只占约 6 秒，
其余全在后端。能缩短反馈环的是把两步分开：

```bash
make syntax     # -fsyntax-only，约 90 秒：只验证"能不能编过"，不产出文件
make fast       # -O0，约 5~6 分钟：功能验证用，产物 mtg_fast.exe
make release    # -O3：正式交付产物 mtg.exe
```

改完代码先跑 `make syntax` 快速失败，通过了再付全量构建的代价。

### 回归测试

```bash
make test               # 全量：CLI、诊断、分析器与各子命令
make check              # 只构建并打印版本
```

| 目标 | 覆盖 |
| --- | --- |
| `cli-check` | CLI 冒烟：帮助、参数校验与目标平台（`tests/cli_smoke.py`） |
| `cli-options-check` | 未知选项、拼写建议、缺值与多余位置参数 |
| `check-command-check` | `check` 前端检查、JSON 诊断与零副作用 |
| `fmt-command-check` | 格式化、幂等、只读默认与显式写回 |
| `tokens-command-check` | 词法可视化、JSON 结构与类型统计 |
| `outline-command-check` | 符号大纲、函数签名、JSON 结构与只读性 |
| `error-codes-check` | 发射码清单与错误码手册一一对应 |
| `undeclared-name-check` | 四条未声明名字出口统一 `E0425` |
| `type-name-check` | 找不到类型 `E0412`、拼写候选与手册同步 |
| `contract-diagnostics-check` | `E0413`、impl 行锚点、重复与多目标歧义 |
| `lint-engine-check` | lint 规则目录、定位、抑制、JSON 与只读性 |
| `range-engine-check` | 区间格运算、溢出/除零/断言证明与只读性 |

除 `cli-check` 需要 Python 外，其余均为纯 C++ 测试程序。`make bench` 会运行与
rustc 的冷编译/体积对照。

---

## 自举现状

仓库正在用 Wei 语言实现一个可自编译的编译器子集：

```text
mtg.exe（stage0）→ bootstrap.exe（stage1）→ bootstrap2.exe（stage2）
→ bootstrap3.exe；要求 bootstrap2 与 bootstrap3 字节级一致
```

- 冻结规格：[src/BOOTSTRAP.md](src/BOOTSTRAP.md)
- stage1 源码：[src/bootstrap.wei](src/bootstrap.wei)

当前覆盖 `Main::main`、整数/字符串变量、赋值、算术、比较、`do.emit::`、`if` / `while`、
函数调用、一维定长数组与 Windows x64 PE，以及一组底层内建函数。在此基础上，
`src/bootstrap.wei` 新增了与 C++ 版对齐的后端结构：三地址 IR（`Ir3`）、常量折叠
（`Fold3`）、死代码消除（`Dce3`）、基本块与回边（`Cfg3`）、线性扫描寄存器分配
（`Ra3`）、x86-64 编码（`Sel3`/`Cg3`/`Emit3`）、PE 布局与节表（`Pe3`/`Sec3`/
`Layout3`）、ELF64 头（`Elf3`）、富诊断（`Diag3`）、格式化与只读检查
（`Fmt3`/`Lint3`/`Doc3`）与方言改写（`Pre3`）。基础设施层另有 `Vec4`（槽向量）、
`Sort4`（八种排序，返回比较次数）、`Hash4`、`Map4`、`Heap4`、`Op4`/`Cc4`/`Reg4`
（指令与条件码/寄存器字典）、`Enc4`（ModRM/REX/SIB 编码）、`Str4`、`Stat4`，
以及 23 组断言的 `SelfTest4`。模块/部件全局状态、元组、模式匹配、
IR 驱动的完整代码生成路径与 Linux ELF 可执行产出仍不在范围内。

手工验证 fixpoint：

```bat
.\mtg.exe build src\bootstrap.wei -o bootstrap.exe
.\bootstrap.exe build src\bootstrap.wei -o bootstrap2.exe
.\bootstrap2.exe build src\bootstrap.wei -o bootstrap3.exe
```

**现状（2026-12-08）**：`src/bootstrap.wei`（16468 行）**首次通过 stage0 编译**，
产物是 780 KB 的 win64 PE，运行输出 `Module Target Generator - bootstrap stage1`
并正常退出。为了让这一步成立，修掉了三个 C++ 侧的真实缺陷：括号表达式后接
二元运算符解析失败、`E0319` 把 `Rt::free(ctx)` 这类代码生成函数误判成内存释放、
分支终止（`if (...) { free(p); return; }`）未参与状态合并。自举闭环仍未达成：
stage1 的 `build` 子命令还没有完整流水线，`bootstrap2` 与 `bootstrap3` 的
字节级一致自然也谈不上。下一步是把 `build` 路径接上，再谈字节一致。

---

## 项目结构

```text
src/main.cpp                    编译器全部实现（约 4.6 万行）：前端、诊断、优化、机器码
src/birt/                       内建 bigint 运行时（C 源码、构建脚本与探针）
src/BOOTSTRAP.md                子集自举冻结规格
src/bootstrap.wei               stage1 自举编译器源码（Wei 编写）
qt-ide/                         BlockFlow IDE（Qt 6 / CMake / Ninja）
qt-ide/src/                     编辑器、编译器集成、调试器、高 DPI 与图标
qt-ide/tests/                   WeiCoreTest / WeiDebuggerTest / BlockFlowSmoke
qt-ide/release/                 1.0.0 安装包与 payload
doc/wei-reference.mdx           语法参考手册源文件（中文 / 双语 / 英文 PDF 同目录）
doc/wei-30min.md                30 分钟上手
doc/language_comparison.md      六语言全维度对比（实测数据与算法）
doc/wei-examples/               60+ 可运行示例 + verify.js
tests/                          纯 C++ 回归与 CLI 冒烟（见 make 目标）
bench/                          MTG vs rustc 冷编译 / 体积对照
scripts/                        npm 构建与冒烟脚本
bin/mtg.js                      npm 命令入口
vendor/mtg.exe                  Windows x64 预编译编译器
ironresponsebench-d324-2026/    IRB 一致性测试集与结果
saolei.wenyan.wei               文言文扫雷示例
package.json                    npm 包定义（@wei-foundation/mtg）
Makefile / build.bat            编译器构建脚本
.github/workflows/              发布到 npmjs.com 与 GitHub Packages
BEYOND-RUST.md                  超越 Rust 计划：六项可证伪指标与 P0–P5 路线
CHANGELOG.md                    更新日志与已知问题
LICENSE                         GNU GPLv3 完整协议文本
```

---

## 贡献与许可证

欢迎通过 Issue 反馈问题或提交 Pull Request。提交前请阅读 [贡献指南](CONTRIBUTING.md)、
[行为准则](CODE_OF_CONDUCT.md)；安全问题按 [安全策略](SECURITY.md) 私下报告。

本项目采用 [GNU GPLv3](LICENSE) 授权，完整协议文本见仓库根目录的 [`LICENSE`](LICENSE)。
