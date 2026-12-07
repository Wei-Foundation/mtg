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

所有 build 参数都经过白名单校验：拼错的选项（如 `-oopt`）会报错退出 2，
并给出最接近的登记选项；多余的第二个源文件同样被拒绝。`-o` / `-target`
的独立取值不能是下一个选项（`-o -g` 会报缺值），前缀式选项
`-emit-norm:` / `-std:` / `-check=` 缺少值也会立即报错。`precompile`
子命令的 `-o` 采用同样的校验。源文件之后写 `--help` 可直接查看用法。

其他子命令：

| 命令 | 说明 |
| --- | --- |
| `mtg check <文件.wei> [--json] [-std:<方言>]` | 只做前端检查（读/改写/词法/语法/单态/类型），不生成可执行文件；`--json` 输出机器可读诊断 |
| `mtg fmt <文件.wei> [--check] [-o <文件>] [--write] [--width=N]` | 只调整空白的格式化器，不改字面量与注释；默认输出到 stdout |
| `mtg tokens <文件.wei> [--json] [--stat] [-std:<方言>]` | 词法可视化：逐 token 打印类型名/文本/行列；`--json` 机器可读，`--stat` 只看类型计数 |
| `mtg outline <文件.wei> [--json] [-std:<方言>]` | 符号大纲：模块/函数签名/部件/全局/import 及行列位置；`--json` 供 IDE 消费 |
| `mtg lint <文件.wei> [--json] [--stats] [--enable=ID]` | 只读静态分析：25 条规则、源码内抑制、级别过滤与 JSON 输出 |
| `mtg ranges <文件> [--json] [--widen=N]` | 编译期整数区间证明：溢出 / 除零 / 断言，输出已证明安全的运算数 |
| `mtg --help` / `-h` / `help` | 打印完整命令行用法 |
| `mtg --version` | 版本、方言、目标与后端信息 |
| `mtg --pipeline` | 打印编译流程与各步骤职责 |
| `mtg --list-codes` | 列出全部内置错误码 |
| `mtg explain <错误码>` | 查看错误码的中英说明与可编译的修复示例 |
| `mtg precompile <文件.wei>` | 把库预编译成 `.mod` 模块接口 |

`mtg check` 与 `build` 共用同一条前端流水线，错误码、行列位置和建议完全一致，
适合 IDE 实时查错或 CI 只验证不打包。退出码：`0` 通过、`1` 源码/前端错误、
`2` 命令行参数错误。JSON 形如
`{"ok":false,"file":"a.wei","phase":"parse","items":0,"modules":0,"imports":0,
"error":{"code":"E0001","message":"...","line":2,"col":14,"len":1}}`；
成功时 `error` 为 `null`。`check` 拒绝 `-o` / `-target` 等 build 专属选项，
也不会写出任何可执行文件。`mtg check a.wei -std:zh -emit-norm:norm.wei` 仍会
导出方言改写结果，方便对照学习。

`mtg fmt` 与 `-emit-norm:` 完全不同：它不改写方言、不解析 AST，只重新排列
空白（花括号缩进、运算符两侧、逗号/分号后、行尾空格），字符串和注释逐字
保留，因此也适用于文言方言。默认把结果写到 stdout，不改动源文件；
`-o <文件>` 写到指定路径，`--write` 显式就地写回，`--width=N` 设置每层缩进
（1..8，默认 4）。`--check` 只报告「第 N 行起需要格式化」并返回 1，
已规范则返回 0，适合 CI 使用；它不能与 `-o` / `--write` 同时给出。
格式化结果幂等：`fmt fmt a.wei` 的第二遍输出与第一遍完全一致。
`tests/fmt_command_check.cpp`（纯 C++）覆盖这些行为，`make fmt-command-check`
一键验证。

`mtg tokens` 只走 read → 方言改写 → lex 三个阶段，不解析 AST、不生成可执行文件，
适合给方言改写排错、给 IDE 语法高亮提供 token 位置。默认逐行输出
`行:列 / 类型 / 文本`，末行是 `Eof`；`--json` 输出
`{"ok":true,"file":"a.wei","phase":"lex","count":N,"tokens":[{"type":"Kw_create",
"text":"create","line":1,"col":1},...],"error":null}`，失败时 `error` 含
`code`/`message`/`line`/`col`/`len`；`--stat` 只按类型名排序列出出现次数。
`-std:<方言>` 先规范化再词法，`-emit-norm:<文件>` 导出规范化结果。
退出码：`0` 成功、`1` 词法错误、`2` 命令行错误。`tests/tokens_command_check.cpp`
（纯 C++）覆盖上述行为，`make tokens-command-check` 一键验证。

`mtg outline` 走 read → 方言改写 → lex → parse 四阶段，只抽取 AST 的
**声明层**：模块（含 priority / 依赖拓扑序 / init / deinit）、函数完整签名
（`name<T>(p: type) -> ret` 与 `export` / `private` / `async` 标记）、
部件及成员、模块级变量、契约、`import` / `use` / 类型别名 / 宏，
每项带 `行:列`。它不做单态化与类型检查，因此类型错但语法可解析的源码
仍能看到结构；也不会生成可执行文件。默认输出缩进树，`--json` 输出
`{"ok":true,"file":"a.wei","phase":"parse","counts":{"modules":1,
"functions":1,"parts":0,"globals":0,"macros":0,"imports":0},
"scopes":[{"kind":"module","name":"Main","detail":"priority=0",
"line":1,"col":1,"symbols":[{"kind":"function","name":"main","detail":"()",
"flags":"","line":1,"col":1}]}],"error":null}`，失败时 `error` 含
`code`/`message`/`line`/`col`/`len`。`-std:<方言>` 与 `-emit-norm:<文件>`
语义与 `check` 一致。退出码：`0` 成功、`1` 语法/前端错误、`2` 命令行错误。

`mtg lint` 是**只读**的源码级静态分析器，位于编译器诊断的上一层：编译器负责
"能不能编译"，lint 负责"编译得过但很可能是 bug"。它不调用前端流水线、
不写回源文件、不生成任何产物，因此可在保存时高频运行。内置 25 条规则
（W1001..W1025），覆盖未使用局部/参数、变量遮蔽、不可达代码、字面量除零、
自比较、重复分支条件、条件里的赋值、自赋值、浮点数直接比较、重复字符串与
魔法数字、TODO 注释、行长/尾随空白/缩进/嵌套/函数长度、重复 import、
空语句与空条件体、链式比较等。每条规则都有稳定 ID、中英级别名、定位、
成因与修复建议：`mtg lint --list` 列目录，`mtg lint --explain W1004` 查单条，
`mtg lint --self-test` 自检规则目录与引擎。

默认只有 `error` 级发现让退出码变成 1；`--fail-on-warning` / `--fail-on-note`
可逐级收紧，`--severity=warning|error` 可过滤输出（默认 `note` 全报）。
`--enable=ID,ID` 只跑列出规则，`--disable=ID,ID` 关闭规则，两者均可在
源码旁的 `.mtglint` 里配置（也支持 `--config=<文件>`）：

```ini
disable = W1016, W1024
max-line = 100
severity = warning
```

源码内可用 `// mtg:ignore[W1001]` 抑制本行、`// mtg:ignore-next-line[W1004]`
抑制下一行、`// mtg:ignore-file[W1016]` 抑制整个文件；抑制按规则 ID 精确
生效，不会关掉同一行的其它问题。`--json` 输出
`{"tool":"mtg-lint","version":1,"file":"a.wei","summary":{"total":N,
"errors":N,"warnings":N,"notes":N},"findings":[...]}`，每条 finding 带
`rule`/`severity`/`line`/`col`/`message`/`suggestion`/`source`，适合 IDE
与 CI 消费；`--stats` 按规则汇总次数，`--quiet` 只留定位行。
退出码：`0` 未发现错误、`1` 命中退出阈值、`2` 用法或 IO 错误。
`tests/lint_engine_check.cpp`（纯 C++）覆盖上述行为，
`make lint-engine-check` 一键验证。
`tests/outline_command_check.cpp`（纯 C++）覆盖文本/JSON/签名/语法错/参数错/
只读性，`make outline-command-check` 一键验证。

Windows 控制台里输入 `-std:中文` 若出现乱码，改用等价的 `-std:zh`。诊断颜色只在
真实终端生效，重定向到管道/文件时自动降级为纯文本，也可用 `NO_COLOR=1` 关闭。

---

### 编译期整数范围证明

`mtg ranges` 是一个**只读**的区间抽象解释引擎（`src/range_engine.h`，纯 C++、
自包含），把"整数溢出只能运行时发现"前移为编译期证明：

```wei
x = 10;
assume(x >= 2);
y = 100 / x;      // 除零：已证明安全
z = 9223372036854775807 + 1;  // R2001：可能溢出
```

它支持赋值、`assume` / `assert`、`if/else`、`while`、`for` 与循环不动点
（加宽 / 收窄），用 `[-∞,+∞]` 表示"未知"而不是猜测。12 条 R2001..R2012
规则覆盖溢出、除零、无法证明或必然失败的断言、不可达分支、移位越界、
未初始化读取等；每条带行列、证据与修复建议。`--json` 输出
`{"file":...,"ok":...,"stats":{"proved_safe":N,"unknown":N,...},"findings":[...]}`，
`--list` / `--explain=R2001` / `--self-test` 不需要源文件。
退出码 `0` 无错误、`1` 有 error 级发现、`2` 参数错误。它只证明数值性质，
不替代 `mtg check` 的语法与类型检查；`make range-engine-check` 一键回归。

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
- **未声明名字统一诊断**：标识符、下标、赋值、函数调用四条路径一律 `E0425`
  富诊断，不再出现有的报错误码、有的只报一句裸文本的情况。建议候选按
  **局部变量 → 全局符号 → 内置函数 → 关键字** 分级取最近的，避免 `int`
  这类短关键字抢走变量名建议；命中时写明候选来自哪一层，没有相近候选时
  给出「先声明 / 先 import」的可操作提示。`mtg check <文件.wei>` 与
  `mtg build` 看到的是同一份诊断。
- **多文件来源**：显示绝对路径、总行数，并区分主源文件与导入模块。
- **找不到类型统一诊断**：Parser 的 `create 后的类型未知` 与 TypeChecker 的
  10 处类型查询出口一律归到 `E0412`（此前前者被误判成 `E0308` 类型不匹配，
  后者是裸文本最终兜底成 `E0000`）。诊断在内置类型、已声明的类与类型别名中
  按编辑距离给候选，例如 `boool` 提示 `bool`；`mtg explain E0412` 可离线查看
  成因与可编译的修复片段。
- **模块契约统一诊断**：`impl 接口 for 模块` 的签名检查统一报 `E0413`，主标签
  落在出错的 `impl` 行而不是文件末尾。缺函数、签名不符、private 实现、重复
  impl 与多目标歧义都在同一条诊断里聚合列出，并附可照抄的修复写法；
  同一接口被两个模块同时满足时明确报歧义，不再由后写的覆盖先写的。
  `mtg explain E0413` 可离线查看成因与可编译示例。
- **离线手册**：20 条中英双语错误码编在编译器里，含成因、最小复现与修复片段。
  覆盖 `E0000`（内部兜底）、`E0004`（枚举 switch 未穷尽）、`E0412`（找不到类型）、
  `E0413`（模块契约不满足）、`E0502`（必然越界）与 `E0503`（必然溢出）——
  编译器实际会发射的码都能 `explain` 查到。

```bash
mtg --list-codes
mtg --list-codes --check  # 自检：发射码与手册是否一一对应
mtg explain E0277       # 等价于 mtg --explain E0277（大小写不敏感）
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
make check              # 构建并打印版本
make cli-check          # python tests/cli_smoke.py：帮助、参数校验与目标平台
make cli-options-check  # 纯 C++：未知选项、拼写建议、缺值与多余位置参数
make check-command-check # 纯 C++：check 前端检查、JSON 诊断与零副作用
make undeclared-name-check # 纯 C++：四条未声明名字出口的统一富诊断
make type-name-check    # 纯 C++：找不到类型 E0412、拼写候选与手册同步
make contract-diagnostics-check # 纯 C++：E0413、impl 行锚点、重复与多目标歧义
make clean              # 清理构建产物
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
tests/cli_options_check.cpp      CLI 选项校验回归（make cli-options-check）
tests/check_command_check.cpp    check 子命令回归（make check-command-check）
tests/fmt_command_check.cpp      fmt 子命令回归（make fmt-command-check）
tests/tokens_command_check.cpp   tokens 子命令回归（make tokens-command-check）
tests/outline_command_check.cpp  outline 子命令回归（make outline-command-check）
tests/type_name_check.cpp        找不到类型诊断回归（make type-name-check）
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
