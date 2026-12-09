# Wei 30 分钟上手

> 目标：30 分钟内从零到能写、能查、能剖析。
> 所有代码块都可直接复制成 `.wei` 文件并跑通；标 `预期输出` 的是实测结果。

---

## 0. 一分钟准备

```bash
g++ -std=c++26 -O0 -w -o mtg_fast.exe src/main.cpp   # 编译编译器（约 1 分钟）
./mtg_fast.exe --version                              # 确认可用
```

`--version` 会打印方言、目标架构与后端信息。正式交付用 `build.bat`（-O3）。

---

## 1. 第一个程序（2 分钟）

`hello.wei`

```wei
create.mod Main::main() {
    do.emit::"Hello, World!";
}
```

```bash
./mtg_fast.exe build hello.wei -o hello.exe
./hello.exe
```

预期输出：`Hello, World!`

**三条规则看懂这个文件**：

1. 每个程序由模块组成，`create.mod 名::成员(...)` 定义成员。
2. `Main::main()` 是入口，无参数。
3. `do.emit::表达式;` 是输出语句，`::` 后面可以串多个部分。

---

## 2. 变量与算术（3 分钟）

`arith.wei`

```wei
create.mod Main::main() {
    create.int a = 17;
    create.int b = 5;
    do.emit::a + b;
    do.emit::a - b;
    do.emit::a * b;
    do.emit::a / b;
    do.emit::a % b;
    do.emit::-a;
}
```

预期输出：`22` `12` `85` `3` `2` `-17`（每行一个）

**要点**：

- `create.int x = 0;` 是声明，`create.<类型>` 是统一的声明形式。
- 赋值不带 `create`：`x = x + 1;`
- `create.temp` / `create.hetero` 用于临时值与异构集合（进阶，见示例目录）。
- 数据是**被动的**：类型里不能写方法，行为必须放在模块成员里 —— 这是 Wei 的硬约束。

---

## 3. 循环（4 分钟）

`sum.wei`

```wei
create.mod Main::main() {
    create.int s = 0;
    for <i>; i <= 1000; i++ {
        s = s + i;
    }
    do.emit::s;
}
```

预期输出：`500500`

**语法不同点**：`for <i>; 条件; 步进 { 体 }` —— 变量名写在尖括号里，不需要 `init` 分号组。

**值得知道的一件事**：这类「累加等差」的循环会被编译期折叠成 O(1)。
把 `1000` 改成 `2000000000`（二十亿），运行时间仍然约 0.16 秒，结果精确。
运行 `mtg stats` 可以看到 `单态化求值` 阶段就是干这个的。

---

## 4. 函数与递归（4 分钟）

`func.wei`

```wei
create.mod Math::fact(int n).int {
    if (n <= 1) { return 1; }
    return n * Math::fact(n - 1);
}
create.mod Math::add(int a, int b).int {
    return a + b;
}
create.mod Main::main() {
    do.emit::Math::fact(6);
    do.emit::Math::add(20, 22);
}
```

预期输出：`720`、`42`

**函数签名格式**：`模块::名字(类型 参数, ...).返回类型`。
不是 `名字(参数: 类型): 类型` —— 类型在前、返回类型用点号引导。

同名模块可以有多个成员：上面 `Math` 出现了两次，这是正常写法，不是重复定义。

---

## 5. 查错三件套（5 分钟）

写错代码时，别急着猜。

```bash
./mtg_fast.exe check x.wei --json     # 只检查，机器可读
./mtg_fast.exe outline x.wei          # 符号大纲：模块/函数签名/全局
./mtg_fast.exe explain E0412          # 错误码：成因 + 最小复现 + 可编译修法
```

以下是真实的诊断输出（`boool` 拼错）：

```
error[E0412]: 找不到类型 'boool'
  --> x.wei:1:18
  |
1 | create.mod Main::f().boool {
  |                  ^^^^^ 方法返回类型：没有这个类型
  = help: 你是否想写 'bool'？
  = 详见: mtg explain E0412（含最小复现与可直接编译的修法）
  = 预判: 你想写的很可能是 'bool'（'boool' 与它只差 1 处编辑）
  = 阶段: 类型与可见性 [6/8]
```

每条诊断都带：位置、**修复建议**、**详见入口**、**预判**、**出错阶段**。
没有"只有错、没有下一步"的诊断。

---

## 6. 静态分析与区间证明（4 分钟）

```bash
./mtg_fast.exe lint x.wei --stats          # 25 条规则，只读
./mtg_fast.exe ranges x.wei                # 整数区间：溢出/除零/不可达分支
./mtg_fast.exe fmt x.wei --check           # 格式校验（CI 用）
```

- `lint`：命名、未用变量、复杂度等；支持源码内抑制与 JSON 输出。
- `ranges`：编译期证明整数不越界，能在不运行的情况下报出潜在溢出点。
- `fmt`：只改空白，不动字面量与注释；输出幂等（跑两遍结果一致）。

---

## 7. 性能剖析（3 分钟）

```bash
./mtg_fast.exe stats hello.wei
```

实测输出：

```
[编译剖析] hello.wei
  阶段         耗时(ms) 进入
  读取源文件          0.000      1
  方言改写            1.029      1
  词法分析            0.006      1
  语法分析            0.044      1
  单态化求值          2.477      1
  类型与可见性        0.109      1
  合计              3.665
  热点阶段: 单态化求值 (2.477 ms)
  顶层项 1  模块 1  import 0
  源文件 3 行 / 58 字节
  状态: 通过
```

```bash
./mtg_fast.exe trace hello.wei -o trace.json
```

`trace.json` 是 Chrome Trace Event 格式，拖进 `chrome://tracing` 或 Perfetto
就是一条按阶段排列的时间轴 —— 不需要装任何插件或第三方库。

---

## 8. 中文方言（2 分钟）

```bash
./mtg_fast.exe build 你好.wei -std:zh -o 你好.exe
```

同一套语义，关键字与诊断都可用中文书写。适合教学与母语阅读。

---

## 9. 常见错误码速查

| 错误码 | 含义 | 第一件事 |
|---|---|---|
| E0101 | 词法错误（未闭合字符串等） | 本行补引号 / 检查非法字节 |
| E0102 | 表达式位置出现类型名 | 写 `(类型)` 强转，或先声明变量 |
| E0103 | 语法结构不符 | 顶层用 `create.mod`，语句用 `do.*` |
| E0205 | 模块成员重复定义 | `mtg outline` 核对成员表 |
| E0425 | 标识符未声明 | 检查拼写 / import / 先 `create` |
| E0412 | 类型名不存在 | 通常附带"你是否想写 X" |

完整 20 条：`mtg --list-codes`；单条详解：`mtg explain <码>`。

---

## 10. 30 分钟路径表

| 时间 | 内容 | 完成标志 |
|---:|---|---|
| 0–1 | 编译出 mtg，跑 `--version` | 看到版本行 |
| 1–3 | 写 hello.wei 并跑出输出 | `Hello, World!` |
| 3–6 | 变量与算术六个运算符 | 六行结果正确 |
| 6–10 | for 循环求和，再改成 20 亿 | 结果精确、耗时不变 |
| 10–14 | 写一个递归函数 | `720` |
| 14–19 | 故意写错，用 check/outline/explain 定位 | 看懂 E0412 的 help 与预判 |
| 19–23 | 跑 lint / ranges / fmt --check | 各出一条结果 |
| 23–26 | 跑 stats 与 trace，看懂热点 | 能说出最慢的阶段 |
| 26–30 | 中文方言跑一遍 | 中文程序正常输出 |

---

## 附：一页速查

```
mtg build <f> -o <exe>     编译出可执行文件
mtg check <f> [--json]     只检查
mtg fmt <f> [--check]      格式化
mtg tokens <f> [--json]    词法可视化
mtg outline <f>            符号大纲
mtg lint <f>               静态分析（25 条规则）
mtg ranges <f>             整数区间证明
mtg stats <f> [--json]     编译剖析
mtg trace <f> -o t.json    时间轴导出
mtg explain <码>           错误码详解
mtg --list-codes           全部错误码
mtg --pipeline             编译流程说明
```
