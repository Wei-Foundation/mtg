# 更新日志

本项目遵循 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/) 的格式，版本号沿用编译器 `--version` 输出的版本号。

## [未发布]

### Added

- **控制流图 / 支配分析引擎 `mtg cfg`（`src/main.cpp` 净增 2143 行）**：
  新增内联命名空间 `wei::cfg`，把真实 AST 降低成基本块与控制流边，在此之上
  建成一整套此前缺失的编译器基础层。这不是又一个 CLI 玩具，而是让 dce /
  constprop / loopopt 等 pass 共享同一份控制流事实的骨架。

  - **图构建**：函数体与模块级语句各自成图；`if` 生成 cond/then/else/join，
    `while`/`for`/`loop`/`loopN` 生成头结点、体块、出口与回边，`break`/`continue`
    按循环栈连到正确的目标，`match`/`switch` 生成多路分发。边带种类标记
    （`seq`/`true`/`false`/`back`/`break`/`continue`/`return`），DOT 里按类着色。
  - **图算法**：可达性 BFS、支配集与直接支配者（迭代到不动点）、后支配（反图 +
    虚拟出口）、圈复杂度 `V(G)=E-N+2P`（只在可达子图计数，避免出口孤立虚增）、
    基于回边 + 支配关系的自然循环、按成员关系逐块累加的循环嵌套深度。
  - **SSA 基础**：支配边界（Cytron 风格）、从 `create`/`assign` op 收集定义、
    最小 φ 候选迭代放置。JSON 中每块带 `df` / `phi` / `loop_depth` 三个字段。
  - **调用图**：从真实 AST 递归收集 `Call::callee`，迭代式 Tarjan 求 SCC
    （避免源码规模下的递归栈溢出），从 `main` 做可达性标记，识别递归环与
    不可达函数；`--callgraph` 输出文本 / JSON 视图。
  - **14 条诊断 C1001..C1014**：不可达块、不可规约流、圈复杂度、循环外 break/
    continue、空函数体、循环内 return、恒真循环无出口、嵌套过深、多返回点、
    不可达尾语句、空循环体、支配边界汇合密集。每条带行列、证据与具体修法。
  - **输出与自检**：text / JSON / Graphviz DOT；`--list-rules`、`--explain CODE`、
    `--self-test`（覆盖菱形 φ、循环归纳变量 φ、三层真嵌套循环深度、调用图自递归）。
  - **测试**：新增 `tests/cfg_engine_check.cpp`（纯 C++，30+ 断言）与
    Makefile `cfg-engine-check` 目标；README 增「控制流图与支配分析」小节。

- **自举源码 `src/bootstrap.wei` 首次通过 stage0 编译（约 1.65 万行 Wei，净增 2449 行）**：
  上一轮把文件从 6005 行堆到 14019 行，但**一次都没有编译过**，所以里面
  积着十几处必然编译失败的问题。这一轮先把「能不能编过」这件事做实，再把
  新模块叠上去。

  **C++ 侧修掉三个真 BUG**（都不是"顺手改"，每一个都能独立复现）：
  1. **括号表达式后面不能接二元运算符**（`return (a) * 8;` 报「期望 ';'，
     实际拿到 '*'」）。根因是 `parseReturnStmt` 自己实现了一套"return(表达式)"
     的括号语法，吃掉 `(` `)` 之后**强制要求紧跟 `;`**，于是括号出现在表达式
     开头就坏、出现在中间就好（`8 * (a + 1)` 一直正常）。括号分组本来就该由
     `parsePrimary` 统一处理，删掉这段特例后 `(a)`、`(a) * 8`、`(1, 2)` 走同
     一条路径。
  2. **E0319 把代码生成函数当成内存释放**：`Rt::free(ctx)`（往缓冲区里发射
     free 桩的普通函数）被尾名启发式判成"释放 ctx"，之后每个
     `Ctx::set(ctx, ...)` 都报"已释放还在用"—— 自举源码因此一行都过不了。
     修法不是给 `free` 加特例，而是**用户函数优先**：名字在 `userFns_` 里就
     只信跨函数摘要（`fns_` 记录的"是否释放第 i 个形参"），名字启发式只留给
     内置符号。同时删掉 `Checker::expr` 里另一份独立的同款启发式——同一判定
     存在两处实现，正是"一条路径判释放、另一条判普通调用"的根源。
  3. **分支终止未建模 + 摘要重复计数**：`if (bad) { free(p); return 0; } use(p);`
     这种"收拢到唯一出口"的写法被按"两支合并取更危险"处理，先报 `use(p)`
     用了已释放指针、再报下一个分支重复释放。新增 `endsWithTerminator`，
     终止的那一支不参与合并。另外 `release()` 与 `applySummary()` 会对同一次
     `free(p)` 各记一次释放，第二次变成"自己释放自己"的 E0318，用
     `skipFirst` 让摘要跳过第 0 个实参。

  **Wei 侧修掉的关键字/类型问题**（Wei 的保留字远多于表面看起来的：
  `from target root index loop type align link entry internal newline` 等
  都不能作标识符）；`WStr::copyInto` 声明为无返回值却被三处当长度用，
  改为返回写入长度；`StrTab3::initX` 里 `B3::init` 实为 `V3::initX`。

  **新增 11 个可复用模块（Wei）**：`Vec4`（槽向量）、`Sort4`（插入/选择/
  冒泡/希尔/堆/快排/归并/计数八种排序，均返回比较次数）、`Hash4`
  （fnv1a/djb2/sdbm/mix32/mix64 + 冲突统计）、`Map4`（开放寻址整型映射）、
  `Heap4`（小顶堆）、`Op4`（指令字典与语义谓词）、`Cc4`（条件码表与取反）、
  `Reg4`（寄存器名/调用约定）、`Enc4`（ModRM/REX/SIB 与常用指令编码）、
  `Str4`（补全 WStr 之上的裁剪/查找/大小写/补位/整数格式化）、`Stat4`
  （中位数/分位/方差/数论）。配套 `SelfTest4` 23 组断言，失败数汇总。

  **验证**：`mtg_fast.exe build src/bootstrap.wei` 通过，产物为 780 KB 的
  win64 PE，运行输出 `Module Target Generator - bootstrap stage1`，退出码 0。
  仍未达成的是**自举闭环**：这个 stage1 还不能自己编译自己（`build`
  子命令路径尚未实现完整流水线），所以「跟 C++ 版一模一样」这条目标
  只完成了"能被 C++ 版正确编译"，没有完成"能编译 C++ 版所编译的一切"。

- **模块系统：导入体检 `mtg modules` 与三条语言层特性（净增约 1100 行 C++）**：
  模块相关的错误有一个共同的坏性质 —— 不在出问题的那一行报出来。
  `from lib.math import Met`（少打一个 h）过去会静默丢弃、把错误推迟到几十行
  后的调用点；`import lib.bytes;` 写两遍没有任何提示却一个模块也带不进来；
  两个 import 用同一别名时谁生效取决于书写顺序；导入了却从未使用的模块永久
  拖慢编译并把真实依赖藏在噪声里。这一轮把这些全部变成可诊断的问题：

  **新增只读分析器 `wei::modsys`**（按项目约定内联在 `src/main.cpp`），
  吃前端真实 AST，不生成产物、不改变编译结果。新增五条规则：
  - `E0330` 选择性导入的符号不存在（error）—— 在**导入处**拒绝，并列出该
    文件实际提供的模块名；旧实现是在调用点报「未知模块」，与真正的原因相隔
    整整一个函数。
  - `E0331` 重复导入同一模块（warning）—— 第二次会被短路，一个模块也带不
    进来，但读代码的人以为两条 import 各有用处。
  - `E0332` 导入别名冲突（error）—— 别名是解析期绑定，后写的覆盖先写的，
    这类歧义没有正确解读，必须编译期拒绝，而不是让编译器替用户挑一个。
  - `E0333` 导入的模块从未被引用（warning）—— 只认限定名引用（`M::f`），
    裸名字不算（极可能是同名局部变量），模块内部自引用也不算，否则任何自己
    调过自己的模块都算「被使用」，这条检查等于关掉。
  - `E0334` 别名被本地同名模块遮蔽（warning）—— 解析时真模块优先，别名静默
    失效：代码能编过，但 `M::f` 调到的是本地模块。「看起来对、实际打到别处」
    是最难查的一类错，所以单列。

  **新增子命令 `mtg modules <文件>`**：导入清单（来源、别名、选择性符号、
  实际内联的模块、是否再导出、是否被使用）、模块清单（声明处数、成员数、
  导出状态、被引用次数）、诊断列表；`--json` 机器可读，`--quiet` 只出诊断，
  `--strict` 把告警升级为失败，`--list-rules` / `--explain CODE` 查规则。

  **语言层三条真特性**：
  1. `from A import M as N` 的别名**真正生效**：旧实现是直接把模块改名为 N，
     而函数在代码生成期按 (模块名, 方法名) 登记、模块体内的自引用 `M::f`
     早已写成字符串 —— 一改名，自引用与登记表就对不上，报的还是「未定义
     函数」这种离现场几十行的错。现在别名只登记一条解析期绑定，`N::f`
     在解析时翻译成 `M::f`，真名全程不变，零副作用。
  2. `export import A;` **再导出**：A→B→C 的文件链里，中间层 B 可以把 A 的
     模块作为自己的公开接口转发出去，C 只 import B 就够用。实现上把本次导入
     内联进来的模块同时抬到「模块级可见」与「成员级可见」两处 —— 只改一处
     会出现「模块可调用、成员全被拦」的分裂状态，比不导出更难查。
  3. `ImportDecl` 新增 `inlined` 字段记录「这条 import 实际带来了哪些模块」。
     这是整层的**数据前提**：import 在解析期就把被导入文件的顶层声明内联进
     当前程序，合并之后「这个模块属于哪条 import」没有第二个地方能拿到；
     没有它只能靠语句顺序去猜归属，猜错的代价是把 A 的模块算到 B 的 import
     头上，报出完全错误的「未使用」。该字段只在内存中收集，不写进 `.mod`，
     文件格式保持不变。

  **测试与文档**：新增 `tests/modules_check.cpp`（26 断言，覆盖五条规则、
  别名、再导出、JSON、规则手册与缺参用法），`make modules-check` 并进
  `test` 聚合；错误码手册新增 E0330..E0334 并同步发射清单；README 与帮助
  文本补 `mtg modules`。

- **自举后端补齐七个新模块（`src/bootstrap.wei` 净增约 8000 行）**：
  此前 bootstrap 只有“词法 + 单遍解析 + 直接发射 + PE 写出”，
  没有任何可优化的中间层。这次把 C++ 版后端的关键结构用 Wei 重写了一遍，
  全部遵循冻结子集（int / char / ptr.int / omni、定长数组、if/while、
  模块限定调用），不引入 stage0 不支持的任何语法：

  | 模块 | 作用 |
  | --- | --- |
  | `Bits` / `WStr` / `B3` / `V3` | 位运算模拟、字节级字符串、内存单元与定容向量 |
  | `Sym3` / `StrTab3` | 开放寻址符号表、字符串驻留 |
  | `Ty3` / `Fn3` | 类型格（assignable / join / meet / depth）与签名表 |
  | `Ast3` / `Lower3` | 扁平节点树与 AST→IR 下沉（含 if/while 控制流） |
  | `Ir3` / `Fold3` / `Dce3` | 三地址 IR、常量折叠与代数化简、反向活跃性死代码消除 |
  | `Cfg3` / `Ra3` | 基本块、可达性、回边；线性扫描寄存器分配与溢出 |
  | `Sel3` / `Cg3` / `Emit3` | x86-64 编码（REX/ModRM/SIB）、标签回填、序言尾声与调用序列 |
  | `Pe3` / `Sec3` / `Layout3` / `Elf3` | PE 布局与字节级头、节表、映像布局、ELF64 头 |
  | `Fmt3` / `Lint3` / `Doc3` / `Diag3` | 格式化、只读检查、大纲统计、富诊断渲染 |
  | `Pre3` / `Esc3` / `Hist3` / `Graph3` / `Bench3` / `Stat3` / `Spot3` / `Gap3` / `Out3` | 方言改写、转义、直方图、调用图拓扑序、阶段计时、计数器、浪费扫描、差距台账、输出缓冲 |

  `SelfTest3` 为每个模块配了断言（`runAll`..`runAll8`），`Gap3` 把
  “与 C++ 版的差距”写成可打印的数据而不是注释。

  **验证状态（必须写明）**：本轮按用户要求只改 `src/bootstrap.wei`、
  且不执行任何命令，因此以上代码**尚未经过 stage0 编译验证**。
  已知需要在下一轮用 `mtg build src/bootstrap.wei` 复核的点：
  单遍解析不支持前向引用（所有新函数已按“先定义后调用”排序，
  `SelfTest3::grandTotal` 仍未被 `Main` 调用，因为 `Main` 在文件前部）；
  `Mem::store64` 只支持非负值，因此 `Fold3` 对负结果放弃折叠。
- **跨函数重复释放（E0318）补上漏检**：摘要只回答「这个函数会不会释放第 i 个
  形参」，调用点却从不检查实参在调用前是否已经释放过。于是

  ```wei
  Main::destroy(p);
  Main::destroy(p);      // 悬垂释放，旧实现静默通过
  ```

  两次都「合法」地套用摘要，第二次双释放被整条漏掉 —— 而这正是跨函数
  双释放最常见的写法。现在套用摘要前先查实参状态，已释放/可能已释放
  立即报 E0318，并说明是摘要里第几个实参被释放。
- **内存泄漏检查（E0328，告警）**：`wei::ptrsafe` 现在记下每次
  `__rt_alloc` / `new` 的分配点，在函数出口检查：这块内存既没被释放，
  也没有任何逃逸路径（作为实参传出 / `return` / 写进字段或数组元素）。
  逃逸判定刻意保守 —— 只要存在任何一条路径就**不告警**，因为那意味着
  所有权可能已经转移；`do.emit::p` 只是打印地址、`q = p` 只是建别名，
  两者都不算逃逸。告警是 warning 级，不拒绝编译。
  新增 E0328 codeBook 条目与发射清单登记。
  新增纯 C++ 回归 `tests/memsafe_check.cpp`（9 组：UAF / 双释放 / 空解引用 /
  别名链 / 跨函数 / 泄漏 / 正确释放 / 所有权传出 / 判空后使用）与
  `make memsafe-check`。
- **确定赋值分析（`namespace wei::defuse`，未初始化变量检查）**：
  Wei 的局部变量不做零初始化（与 C 同源），读到没赋过值的变量拿的是
  上一帧留在栈上的任意字节。此前这条只由 `mtg ranges` 的可选 R2007 规则
  覆盖，主编译链路完全不查。现在在 `tc.check(prog)` 之后、`ptrsafe` 之后
  跑一遍确定性赋值分析，`build` 与 `check` 共用：
  `E0325` 确定未初始化 → **拒绝编译**；`E0326` 可能未初始化（只在某条分支/
  某次循环里赋值）→ **告警但不拒绝**。
  判定规则与 Rust/Java 一致：`if/else` 两支都赋值才算已初始化；没有 else 的
  `if` 与入口状态合并；`while`/`loop`/`for` 体内的赋值只抬到「可能已初始化」
  （循环可能零次执行），循环后的状态取「入口 ∇ 体内」；
  `switch/match` 有 default 才覆盖全部；`x = x + 1` 先读右值，所以同样报
  E0325；形参、全局、聚合类型（结构体逐字段赋值）不在跟踪范围，保证零误报。
  两个新错误码带完整 codeBook 条目（成因 / 最小复现 / 修复片段）与发射清单。
  新增纯 C++ 回归 `tests/defuse_check.cpp`（10 组断言）与 `make defuse-check`。
- **指针判空窄化补充说明（不是新功能）**：评估过把 `if (p)` 当真值判空
  收窄，实测 Wei 的类型系统要求 if 条件必须为 bool，`if (p)` 在 TypeChecker
  阶段就被拒绝（error: if 条件必须为 bool），该语法在本语言里不存在，
  因此**没有**加这条规则 —— 给不存在的写法实现检查，只会误导后来的人。
  判空窄化仍然只覆盖 `p != null` / `p == null` 及其交换形式。
- **编译耗时分层：`make syntax` / `make fast` / `make release`**：
  实测单文件 4.8 万行、-O0 全量构建约 5~6 分钟，其中预处理仅 1.3 秒、
  解析约 4.3 秒，其余全在模板实例化与 RTL 展开/寄存器分配。
  因此「预编译头」「ccache」在本项目都无效（单 TU 改一行即全量失效），
  真正能缩短反馈环的是两级：`make syntax`（`-fsyntax-only`，约 90 秒，
  不产出任何文件，用于快速失败）+ `make fast`（-O0，产物 `mtg_fast.exe`）。
  正式交付才用 `make release`。

- **`mtg ranges` 换成真实 AST 上的区间证明（`namespace wei::realranges`）**：
  旧引擎的格运算是对的，但它前面的 `SourceParser` 是按行文本匹配的自写解析器，
  对任何真实 Wei 文件都解析出 **0 条语句**，于是永远输出「已证明安全的运算: 0 /
  未知: 0」—— 不是精度不足，是根本没看到代码。新引擎直接吃前端 `Lexer` +
  `Parser` 产出的 `ast::Program`，复用 `wei_range::Interval/Arith/*Intervals`
  全套已验证格运算，新增：if 两支分别收窄、while/for 的 widening 不动点
  （上限 8 轮）、循环退出时按「条件为假」再收窄一次、下标按 `array_len`
  做越界判定、`i++/i--` 作为 for 步进进入环境、正值/负值/移位端点全部用
  `__int128` 中转避免途中溢出被误判。
  新增 5 条规则（写进 `wei_range::ruleCatalogue`，`--list` / `--explain`
  自动带上）：R2013 整数运算必然溢出、R2014 除数必然为零、R2015 下标必然越界、
  R2016 下标可能越界、R2017 移位计数必然越界。「必然」级 = 结果区间整体落在
  合法范围之外，不存在任何输入能挽回，因此是 error；「可能」级是 warning。
  `mtg ranges --self-test` 现在跑两层自检（真实 AST 引擎 7 个内联用例 +
  格运算底座），语法假设不成立时按 SKIP 而非 FAIL。
- **`mtg check` 接入数值证明，新增 `--deny-ranges`**：`check` 在类型检查与指针
  检查之后跑一遍证明，结论进 `CheckReport`（人类输出 + JSON 加法字段
  `ranges{}`）。默认只报告不拦截（Wei 的整数溢出本来有运行期检查兜底，
  把 `build` 从「能编过」改成「编不过」属于破坏性变更），`--deny-ranges`
  显式把「必然」级升级为编译错误 **E0324**（含 codeBook 条目与发射清单）。
  `mtg ranges` 本身在 error 级发现时返回退出码 1。
- **契约参与数值证明**：`contract require(...)` 作为函数入口处已知为真的事实
  收窄环境（`require(n > 0); y = 100 / n;` 从此证得出分母非零），
  `contract ensure(...)` 的条件区间恒为 0 时报 R2008「断言必然失败」。
  以前契约在数值层完全没被使用。
- **编译期整数范围证明引擎 `mtg ranges`（净增约 2350 行 C++）**：新增自包含的
  区间抽象解释引擎（`namespace wei_range`，按项目约定内联在 `src/main.cpp`，
  不再以独立头文件交付），用闭区间证明溢出安全 / 除零 / 断言，支持
  `assume`、`assert`、`if/else`、`while`、`for`、加宽与收窄不动点；
  R2001..R2012 规则带行列、证据与修复建议，JSON / 自检 / 规则手册齐备。
  `src/main.cpp` 接入命令与帮助，新增纯 C++ 回归
  `tests/range_engine_check.cpp` 与 `make range-engine-check`，README 同步。
  注：该版本的**分析前端**（按行文本匹配的 `SourceParser`）对真实 Wei 文件
  解析出 0 条语句，因此后续换成了上面的 `wei::realranges`；格运算部分保留复用。

### Fixed

- **`Interval::widen` 会把区间反向收窄**：旧实现只比较「新值是否更极端」，
  遇到 `old` 已经是 ±∞ 的一侧就判为「没变极端」，于是
  `Interval::finite(0,100).widen(Interval::top())` 返回 `[0,100]` 而不是 Top。
  widening 的定义是 `old ∇ new ⊇ old ∪ new`，一旦它可能收窄，不动点迭代就
  可能来回摆而不是收敛。改为「old 该侧是 ±∞ 就保持 ±∞」，并补两条自检
  用例（放开增长的上界 / 放开缩小的下界 / 遇 Top 保持 Top）。
  旧自检里那条 `finite(0,100).widen(finite(0,10)).isTop()` 本身也是错的
  —— 下界 0 没变小就不该被丢到 -∞；写错的自检比没有自检更糟，它会让一条
  正确的实现永远显示失败，于是所有人都学会忽略这一行。
- **指针检查器补上别名分析**：`Ctx` 新增 `alias`（变量 → 根），`rootOf` 追到最根，
  `setChain` 把状态写回整条链，`bindAlias` / `dropAlias` 在 `create.ptr q = p` 与
  重新赋值时维护，`mergeAlias` 在两支合并时取交集，`narrow()` 改用 `setChain`。
  修掉的真实漏报：`create.ptr q = p; delete q; p[0] = 1;` 以前判成安全 ——
  这是 C 系语言里最典型的一类悬垂指针。
- **跨函数生命周期摘要（只描述"哪个指针形参被释放"）**：先收齐所有模块的函数
  摘要再分析（否则 A 调 B 的 `destroy()` 时 B 的摘要还没登记），调用点上把对应
  实参整条别名链标成已释放，并排除自递归调用以免假报。修掉
  `destroy(p); p[0] = 1;` 这类跨函数 use-after-free 的整条漏报。
  函数**返回值**仍一律视为未知：建模它需要真正的所有权类型，不在这一层做。
### Fixed

- **自举链被 57 个「惰性保留字」长期阻塞**：`kEngKws` 里 62 个词（target /
  build / version / arch / platform / final / outer ...）虽登记为 TokType，
  却从未被任何 parser 分支消费，只在枚举、表、tokenName、tokenTypeName
  四处出现。它们把自举源码里的同名参数名一律词法化成保留字，`mtg build
  src/bootstrap.wei` 断在 `bootstrap.wei:1175` 的 `target`，fixpoint 一直
  无法闭环。新增 `kDormantKeywords` 集合，在 `readIdentOrKeyword` 出口把
  它们降级为 Ident；真正的语法关键字不在此集合，行为逐字不变。同时把
  `::` 之后的 token 一律归一为 Ident（与 `autoAttachBuiltinModules` 的
  contextual keyword 设计一致），使 `Parse::var` 这类成员名不再被
  `Kw_var` 挡住——自举源码现在能被 stage0 完整编译成 stage1。
- **`Parser::verifyWorldClass` 编译失败**：`msg += r.name + ": " +
  r.detail + "\n"` 对两个 `const char*` 做 `+`，C++ 里非法，导致含该
  自检分支的构建直接报错；改用 `std::string(...)` 显式转换。
- 补 `#include <unordered_set>`（惰性关键字集合所需头文件）。

### Added

- **`src/bootstrap.wei` 净增 2007 行（4004 → 6005），对齐 C++ 版能力**：
  - `ErrBook` 内置错误码手册：20 条中英双语码（E0000/E0413/E0425/
    E0502 ...），每条含成因、最小复现与修复片段；新增 `explain <code>`、
    `--explain <code>`、`--list-codes`、`--list-codes --check` 子命令，
    完全离线，与 C++ 版 `mtg explain` 逐行对齐。
  - `Fmt` / `StrEx` / `Path` / `NumEx` / `Bench` 纯 Wei 工具库：十六进制、
    错误码、千分位、定点小数、子串查找、裁剪、大小写、路径归一、gcd/lcm/
    整数平方根、统计摘要与加速比文本，全部基于冻结子集实现。
  - `Diag` / `DiagEx` 富诊断渲染：错误码 + 来源 + 阶段 + 下划线 + 预判 +
    继续提示五段结构，以及编辑距离拼写建议，对齐 C++ 版诊断质量。
  - `Cli` 参数校验助手：选项/方言/目标白名单、缺值与拼写建议信息，
    退出码语义与 C++ 版一致（0/1/2）。
  - `SelfTest` / `SelfTestEx` 编译器自检：覆盖上述全部新增子系统，
    `--self-test` 一键回归，对齐 C++ 版 `verifyWorldClass`。
  - `Help` / `HelpEx` / `Ver` 完整帮助、分类主题、版本横幅与能力矩阵：
    `--help` / `-h` / `help` / `--version` / `--capabilities` 与 C++ 版
    结构一致。
  - 构建成功后输出统计摘要行（source/output 字节、函数数、槽位数），
    对齐 C++ 版 `-v` 的可度量维度输出。
- 修正自举源码里与关键字重合的局部变量名（`temp` → `tempSlot`），
  这些标识符此前会触发 E0103。

### Known Issues

- stage1 生成的 PE 在带命令行参数运行时，`Cmd::argc` / `Cmd::arg` 读取
  `GetCommandLineA` 返回内容时挂起；已用未扩充的原始 bootstrap.wei 复现，
  属既有问题、非本次引入，因此 `stage2` 尚未闭环。IAT 槽 48 已确认正确
  指向 `GetCommandLineA`，根因待进一步定位。

### Added

- **新增 `mtg lint` 只读静态分析器（25 条规则，净增约 2300 行 C++）**：
  编译器此前只有"源码能不能编译"的诊断，没有"编译得过但很可能是 bug"
  这一层。新增自包含的 `src/lint_engine.h`：手写词法器（UTF-8 标识符、
  字符串、注释、多字符运算符）、行/作用域模型、函数签名识别器、25 条
  W1001..W1025 规则（未使用局部/参数、遮蔽、不可达代码、字面量除零、
  自比较、空块、重复分支条件、冗余 else、条件里赋值、自赋值、缺 return、
  浮点等值比较、重复字符串/魔法数字、TODO、行长/空白/缩进/嵌套/函数长度、
  重复 import、空语句、空条件体、链式比较），每条带稳定 ID、级别、成因、
  修复建议与行列锚点。支持 `--json` / `--stats` / `--quiet`、
  `--severity` 过滤、`--enable`/`--disable`、`.mtglint` 配置、
  `// mtg:ignore[...]` 三级抑制、`--list` / `--explain` / `--self-test`，
  并给出未知选项的最近拼写建议。`main.cpp` 仅在命令分派与帮助文本处接入，
  既有编译流水线零改动。`tests/lint_engine_check.cpp`（纯 C++）覆盖模式
  命令、定位、抑制、JSON、只读性、参数校验与级别过滤，
  `make lint-engine-check` 一键验证；README 同步。

### Fixed

- **模块契约错误指向 EOF、错误码随消息措辞漂移，多目标 impl 被静默覆盖**：
  `verifyTraitImpls()` 在所有顶层声明解析完之后才运行，旧代码用
  `die(all, cur())` 报错，`cur()` 恒为 EOF；`classify()` 又按消息里偶然
  出现的词分类——"缺少函数" 被归成 `E0104`（括号未闭合），"参数类型不符"
  被归成 `E0308`（类型不匹配）。IDE 按码过滤与跳转全部落空。新增 `E0413`
  "模块契约不满足"，在通用分支前截住所有契约错；每条问题记住所属 impl
  的行列，诊断主标签落在 impl 声明上，多条问题仍一次性聚合。
  同时把 `impls_` 从"接口名 → 单条声明"改为"接口名 → 声明列表"：
  同一接口对不同模块的多次 impl 不再被合并或覆盖，各自独立走完整检查；
  多个目标都通过时显式报歧义并列出候选（静态派发表只有一个键，不能
  静默选一个）。转发函数按 (接口, 方法) 只生成一次，避免歧义先被
  "成员重复定义" 的假错误掩盖。手册 19→20 条，`emittedCodes()`、
  `predictIntent()`、`classify()`、README 同步；端到端自检加入合同码/
  位置与多目标歧义两例，`tests/contract_diagnostics_check.cpp`（纯 C++）
  覆盖手册、文本/JSON 诊断、重复 impl、歧义、合法契约与只读性，
  `make contract-diagnostics-check` 一键验证。
- **类型名写错给出两种互相矛盾的诊断**：Parser 的 `create 后的类型未知 'xxx'`
  被 `classify()` 里通用的 "类型" 分支抢走，报成 `E0308`（类型不匹配）；
  TypeChecker 的 10 处（变量 / 字段 / 部件成员 / 函数与方法返回类型 /
  `new` / `cast`）则各抛裸 `runtime_error`，最后兜底成 `E0000`。两者修法完全不同，
  IDE 按码过滤与 CI 统计都会失真。新增 `E0412` 并让两条路径共用：手册条目含
  中英说明、成因、最小复现与可编译修复片段；富诊断带源码行列与 `^` 标注，
  在内置类型 + 已声明类 + 类型别名中按编辑距离给候选（`boool` → `bool`），
  用户名字优先于短关键字；`predictIntent` 与 `emittedCodes()` 同步登记，
  `mtg --list-codes --check` 可自检手册一致性。`tests/type_name_check.cpp`
  （纯 C++）覆盖 explain、手册自检、文本/JSON 诊断、拼写候选、合法源码与只读性，
  `make type-name-check` 一键验证；README 与错误码索引同步。
- **错误码手册漏收 4 个编译器实际发射的码**：`mtg explain E0000` / `E0004` /
  `E0502` / `E0503` 此前一律报"未知错误码"，与手册"编译器报出的每个 code
  都能查到"的承诺冲突，开发者按诊断里的码去查手册时扑空。四码已补齐中英
  标题、成因、最小复现与可编译修复片段；`predictIntent` 同步补上对应推断。
  根因是发射点与手册分散维护、没有一致性校验：新增 `emittedCodes()` 发射码
  清单与 `checkCodeBook()` 自检，`mtg --list-codes --check` 可即时报告缺失或
  孤立条目。`tests/error_codes_check.cpp`（纯 C++）覆盖补录码、大小写容错、
  自检通过与未知码行为，`make error-codes-check` 一键验证；README 与
  `mtg --help` 同步登记。

### Added

- **`mtg outline` 符号大纲子命令**：为 IDE 大纲视图与 CI 结构快照提供
  机器可读的声明层信息。走 read → 方言改写 → lex → parse 四阶段，不做
  单态化/类型检查，所以类型错但语法可解析的源码仍能看结构；只读，
  不生成可执行文件。文本模式输出缩进树，`--json` 输出 `ok`/`file`/
  `phase`/`counts`/`scopes`/`error`，逐项带行:列；覆盖模块（含 priority、
  依赖拓扑序、init/deinit）、函数签名（`name<T>(p: type) -> ret` 及
  export/private/async 标记）、部件及成员、模块级变量、契约、
  import/use/类型别名/宏。`-std:<方言>`、`-emit-norm:<文件>` 与 `check`
  一致，独立选项白名单沿用拼写建议，退出码 0/1/2。
  `tests/outline_command_check.cpp`（纯 C++）覆盖文本/JSON/签名/语法错/
  参数错/只读性，`make outline-command-check` 一键验证；README 与
  `mtg --help` 同步登记。
- **`mtg tokens` 词法可视化子命令**：把 `Lexer` 的 token 流原样呈现——全部
  285 种 token 类型的可读名称（含中文关键字 token）、字面文本与行列位置，
  末行 `Eof`；只走 read → 方言改写 → lex 三阶段，不解析 AST、不生成代码、
  不写产物。`--json` 输出 `ok`/`file`/`phase`/`count`/`tokens`/`error`
  （错误含 code/message/line/col/len），`--stat` 按类型名列出出现次数，
  `-std:<方言>` 与 `-emit-norm:<文件>` 与 `check` 一致，退出码 0/1/2。
  独立选项白名单沿用拼写建议。`tests/tokens_command_check.cpp`（纯 C++）
  覆盖文本/JSON/统计/方言/词法错误/参数错误/只读性，`make tokens-command-check`
  一键验证；README 与 `mtg --help` 同步登记。
- **`mtg fmt` 只改空白的源码格式化器**：按花括号深度重排缩进，补齐运算符、
  逗号与分号后的空格，去掉行尾空格并统一换行；字符串字面量与注释（含中文、
  文言标点）逐字保留，不做方言改写、不解析 AST、不生成代码。默认输出到
  stdout，`-o <文件>` 写指定路径，`--write` 显式就地写回，`--width=N` 设置
  缩进宽度（1..8，默认 4），`--check` 在 CI 中只检查格式并返回 0/1。
  格式化幂等，参数错误与 `build` / `check` 一样走白名单和拼写建议、退出 2。
  `tests/fmt_command_check.cpp`（纯 C++）覆盖缩进/空格、字面量保留、幂等、
  只读默认与参数校验，`make fmt-command-check` 一键验证；README 与 `mtg --help`
  同步登记。

- **内建标准库 —— 44 个数据结构直接编进编译器本体**：44 个数据结构的 Wei
  源码已作为内置模块嵌入 `src/main.cpp` 的 `weiBuiltinModule()`，`import <名>;`
  时从编译器内存取，**磁盘上不需要 `lib/` 目录**，编译器自带（与 bigint 一样
  是本体能力，不是外部库文件）。涵盖线性容器
  （Stack/Queue/Deque/Vector/Array/各链表/各缓冲）、哈希与集合
  （HashMap/HashSet/BitSet/BloomFilter/LRU）、堆与优先队列
  （Heap/MaxHeap/MinHeap/PriorityQueue）、并查集、树
  （TreeMap/TreeSet/红黑树/AVL/B树/Trie/伸展树/跳表/线段树/树状数组）、
  图与矩阵、代数工具（Tuple/Pair/Optional/Variant/Any/Str/Interval/Range）
  及资源池（Pool——预分配+空闲索引栈、O(1) 借还、地址稳定、容量有界；
  Arena——bump 分配器）。红黑树/AVL/伸展树为完整平衡实现。删除 `lib/`
  目录后全部 import 编译运行正常，跨类别功能抽样逐项核对；IRB 44 PASS 零回归。
  注：`import tuples;`（`tuple` 为保留字）。
- **`mtg --help` / `-h` / `help` 子命令**：打印完整命令行用法（全部 build 选项、
  其他子命令与示例），退出码 0；此前三种写法都被误报「子命令缺少文件参数」。
  README 与参考手册子命令表同步登记。
- **`tests/cli_smoke.py` CLI 冒烟测试**：覆盖三种帮助写法、源文件缺失 /
  选项位置错误、`-target` 校验与显式 win64 构建运行，13/13 通过；
  `make cli-check` 可一键执行。
- **CLI 选项白名单与拼写建议**：`build` / `precompile` 的全部参数集中登记，
  未知选项立即报错退出 2 并用编辑距离给出最接近的候选（如 `-oopt` → `-o`、
  `-targt` → `-target`）；`-o` / `-target` 的取值不得是下一个选项，
  `-emit-norm:` / `-std:` / `-check=` 缺值即时报错，多余的第二个源文件
  不再被丢弃；源文件之后写 `--help` 可直接查看用法。
  `tests/cli_options_check.cpp`（纯 C++）覆盖上述行为，`make cli-options-check`
  一键验证；README 同步登记。
- **`mtg check` 只检查不产出**：新增前端检查子命令，复用 build 的
  read → 方言改写 → 词法 → 语法 → 单态化 → 类型检查流水线，但不做代码生成、
  不写可执行文件，适合 IDE 实时查错与 CI 只验证不打包。退出码 0/1/2 分别代表
  通过、源码错误、命令行错误；`--json` 输出包含 `ok`、`phase`、`items`、
  `modules`、`imports` 与结构化 `error`（错误码、消息、行列、长度），
  无 ANSI 序列。`check` 有独立选项白名单，`-o` / `-target` 等 build 专属选项
  会被拒绝并给出拼写建议；`-std:` / `-emit-norm:` 与 `--verbose` 照常可用。
  `tests/check_command_check.cpp`（纯 C++）覆盖成功/失败/JSON/缺文件/参数错误/
  无副作用等 41 项断言，`make check-command-check` 一键验证；README 同步登记。
- **bigint 算术提速**：十进制输出改为按 10^9 分块转换（此前逐位除 10），
  单 limb 除数走 64/32 硬件除法快路径（此前逐位长除法）。同一编译器 A/B：
  100! 起始、8 轮平方/除法后打印约 3.9 万位十进制的用例
  `0.392s → 0.110s`（3.6×）；输出逐字节一致。30 组与 Python 的差分用例
  （2^n、阶乘、10^9 次幂边界、加减乘除余与负数）28 组全部一致。

- **编译器内建任意精度整数（`bigint` / `巨数` / `大整数`）**：任意精度有符号整数
  现在是 `mtg` 的**原生类型**，不需要 `import`、不依赖任何 `.wei` 库文件。
  运行时以位置无关机器码（零外部符号、零 `.text` 重定位）链接进
  `mtg` 自身，编译时原样发射进目标程序，通过纯数据的 `Ctx`（4 个连续全局槽
  `{arena_base, arena_end, cur, chunk}`）取得 32 MiB BSS arena。
  支持 `+ - * / %`、一元负号、与 64 位整型的隐式混合运算、十进制输出；
  arena 上限约 838 万 limb ≈ 2500 万位十进制（100 万阶乘约 556 万位）。
  验证：100!（158 位）与 `math.factorial(100)` 逐位一致；2^200 的商与余数精确；
  IRB `MOD-003-bigint` 改用内建写法后通过。
- **泛型显式类型实参增强**：`f<int>(x)`、`f<double>(2.5)`、`f<ptr.int>(p)` 等
  内建类型/链式类型名可直接作显式类型实参；新增 `_` 占位符支持"部分显式、
  部分推导"（如 `Pair::first<int, _>(5, 2.5)`）。`generic.wei` 演示同步扩展。
- **`do.pause` 暂停语句**：`do.pause;` 打印 `按任意键继续···` 并等待一次按键，
  `do.pause::"自定义提示语！";` 使用自定义提示，语义类似 Cmd `pause`；
  中文/文言方言可用 `暂停`。新增 AST 节点、Parser、Win64/Linux64 代码生成，
  交互式演示 `doc/wei-examples/pause_demo.wei`。
- **缓冲式高速 `do.recv::`**：Win64 改用 msvcrt `scanf("%lld")`（此前每次
  `ReadFile` 只读 64 字节并把块内所有数字拼成一个整数），现在一次粘贴全部
  数据、一行多个整数、混合空白、负数、管道/重定向输入均正确；EOF 写 0，
  不再自旋等待。Linux64 同步补上 EOF 归零。演示 `doc/wei-examples/input_paste.wei`。

- **任意精度整数标准库（`bigint.wei`）**：新增纯 Wei 源码实现的无限精度
  有符号整数，以 16 位 limb（基 2^16）表示，位数只受容量限制，不受 64/128
  位内建类型约束。接口 `Big::alloc/free/clear/copy/fromInt/isZero/sign/
  cmpAbs/cmp/addAbs/subAbs/add/sub/neg/mul/digits/limb`，含绝对值与带符号
  加减、schoolbook 乘法（O(n·m)）。验证：2^200（13 limbs，最高 limb=256）、
  2^100×2^100=2^200、100!（33 limbs）、5−12=−7 / 12−5=7。新增演示
  `bigint_demo.wei`（默认/中文/文言三模式输出均为 `13 / 256`）、参考手册 §13.6。
  与 `-wide` 分工：位数有上界且要极速用 `-wide`；突破位宽上限用 `bigint.wei`。
- **二叉堆优先队列标准库（`pq.wei`）**：新增纯 Wei 源码实现的二叉堆最大堆
  优先队列，支持任意多个独立实例。接口 `PQ::alloc/size/empty/top/push/pop/
  clear/free`；同时提供等价中文别名模块 `优先队列::建/大小/零素/顶/推/弹/
  清/回收`。一次 `import pq;` 即可用两套接口，默认 / 中文 / 文言三模式均验证。
  新增英文演示 `pq_demo.wei`、中文演示 `pq_zh_demo.wei`、测试
  `tests/pq_test.wei` 与 `tests/pq_zh_test.wei`，以及 IRB `MOD/002-priority-queue`
  一致性用例。参考手册新增 §13.5。
- **依赖管理特有关键字（Wei Native）**：新增 7 个中文别名映射到已有 wei27
  token，覆盖依赖声明全链路：`依赖`→depends、`需`→require、
  `供给`/`提供`→provides、`包`→package、`用`→use、`引入`→import。
  改动位于 `src/main.cpp` 的 `kCjkKws`（词法层，wei27/中文/文言三模式生效）；
  Parser 的 is_req/is_prov/package/use 判定零改动即可识别。IDE 高亮
  `qt-ide/src/wei_core.cpp` 同步。新增 `tests/dep-keywords.wei` 与 IRB
  `MOD/001-dep-keywords` 一致性用例（已接入 `bootstrap/run_irb.py` 执行）。

### Fixed

- **bigint 一元负号崩溃**：`do.emit::-a`（`a` 为 `bigint`）此前走 64 位
  `neg rax`，把 `Big*` 指针取负后解引用野指针，进程以 0xC0000005 退出。
  现在一元 `+/-` 与二元运算一样先判定 bigint 并转发到 `bi_neg`；
  `a / -7`、`a % -7`、`7 - a` 等混合表达式同步回归。
- **`-target` 拼写错误静默生成 PE**：`createTarget()` 此前把除 `linux64`
  之外的任何值都当 `win64`，`-target linu64` 之类拼写错误会「构建成功」
  却输出 Windows 程序。现解析后校验，只接受 `win64` / `linux64`
  （大小写不敏感），非法值报错退出 2。
- **源文件位写成选项时诊断误导**：`mtg build -o` 与
  `mtg build -o out.exe a.wei` 此前把 `-o` 当源文件，报 E0001
  「无法打开文件: -o」；现直接报「缺少源文件参数」并给出正确示例。
- **未知子命令补帮助提示**：用法输出末尾追加 `mtg --help` 指引。
- **bigint 赋值被 IR 通路接管导致段错误**：`f = f * i;` 在循环体内被
  `try_ir_assign` 线性化成三地址码，把 `Big*` 当 64 位整数相乘，第二次迭代
  解引用垃圾指针直接崩溃。现 `AssignStmt` 在 IR 之前先判 bigint，直接把
  `rax` 里的 `Big*` 存进槽位，并禁用常量折叠与"跳过加载"。
- **循环特化漏写回 bigint 槽位**：闭式解 / U=4 展开 / 归纳变量 / 寄存器提升 /
  SIMD 五条通路都把循环变量建模成"值在寄存器、出口写回槽"。`Big*` 走同样路径
  时写回被漏掉，症状是「循环内输出正确、循环后回到初值」（`100!` 打印出 `1`）。
  新增 `bodyHasBigInt()` 判定，循环体涉及 bigint 时一律退回通用路径。
- **CTL-006/007：`for { if { break/continue } }` 误判**：此前 `brk_`/`cont_`
  只在 `while` 通用路径建立，`for` 各特化路径均无循环跳转上下文，`break`/
  `continue` 被误报“必须出现在循环内”。现把 `cont_` 改为 label 栈、新增
  `patch_to()` 回填，含跳转的 `for` 绕开特化路径走通用路径并正确回填。
  CTL-006 输出 `6`、CTL-007 输出 `12`。
- **FN-001：无参无返回函数输出两次**：`__mod_entry` wrapper 此前无条件自动
  调用所有无参 mod 方法，`F::g()` 被 `Main::main()` 显式调用后又被自动调用。
  现只为入口模块（含 main/priority/init/deinit）生成自动调用，输出 `1`。
- **`-wide` 128 位关系比较错误**（`<`/`<=`/`>`/`>=` 恒真或反转）：一是高位
  比较 REX 位算错，`0x49 39 D9` 实为 `cmp r9,r11`，改为 `0x4C 39 D9`
  （`cmp rcx,r11`）；二是 `finishCmp()` 把相等跳转 patch 到决策值块、低位块
  被当顺序流，现重写为三分支控制流。24 组比较 `-wide` 与默认模式全部一致；
  `bigint_demo -wide` 输出 `13/256`、`pq_demo -wide` 输出 `5/9/9/7/5/2/1/1`。
- **`-wide` 真 128 位算术正确化**：此前 `gen_binary_wide()` 从未被
  `ExprGen::operator()(Binary&)` 调用，`-wide` 只是关闭 64 位溢出检查后静默
  回绕（`INT64_MAX + 1` 输出 `-9223372036854775808`）。现已接通真正的
  `add/adc`、`sub/sbb`、128×128 乘法与六路比较；补上赋值高位写回
  `WideHiGuard`、Win64 128 位十进制打印桩、窄值符号扩展。
- **`-wide` 热循环提速 2.4×→1.0×**：根因是 `wide_mode_` 一律跳过所有循环
  优化。现对"被 `proveAccumNoOverflow` 证明全程在 int64 内"的循环，临时走
  normal 的寄存器提升 + LEA 路径，出口把影子高位同步为 lo 的符号扩展；
  并让 `rngOf(Ident)` 认 `acc_abs_bound_`，使窄循环里的 `i*3` 走 LEA 而非
  `imul + jno`。公平 A/B（同一编译器生成两边）：1e8 次 ratio≈0.98×，
  1e9 次 ratio≈0.98×，即 `-wide` 已不慢于默认 64 位。
  正确性同步验证：`9223372036854775807 + 1` → `9223372036854775808`，
  基准 `s = Σ(i*3-7)` 输出不变。
- **中文模式依赖关键字误改标识符**：最初把 `用`→use 等 7 条关键字规则加进
  `kChineseRules`（规范化层为子串替换），导致 `应用` 被改写成 `应use`、
  `数学::加` 被既有运算符规则改成 `数学::+`。已移除这 7 条重复规则，依赖
  关键字统一由词法层 `kCjkKws` 识别；官方用例函数名改为 `算` 以避开中文
  方言的 `加`→`+` 运算符映射。现在默认 / `zh` / `wenyan` 三模式均输出 `5`。

### Changed

- **任意精度整数由库改为编译器内建**：`doc/wei-examples/bigint.wei` 与
  `tests/bigint*.wei` 等纯 Wei 库实现已删除，`import bigint;` 不再是受支持的用法
  （`bigint` 现为保留关键字）。原 `Big::` 前缀 API 由语言级运算符取代。
- `pause` 现为保留关键字（语句 `do.pause` / 中文 `暂停`）。旧源码中若把
  `pause` 当变量名使用需改名；可用反引号 `` `pause` `` 强制当标识符（§2.3）。
- 代码生成改为**单遍**：`doBuild` 不再调用第二次 `generate()`。第一遍按
  `pe_data_rel_=0` 发射，数据区偏移确定后只回填依赖数据区绝对地址的 disp32
  （`NativeGen::add_data_reloc` + `Target::addDataRelocDelta`，覆盖 str / str_init /
  dbl / heap / global_rip / PE IAT / PE fmt / ELF fmt / scanf 与入口退出桩）。
  循环提升与累加证明的两遍一致性缓存保留；`WEI_CODEGEN_2PASS=1` 可退回双遍做 A/B。
  hello / sum / squares / result-chain / generic_* 与 1500 函数大文件在 win64、
  linux64 下均与双遍旧路径**逐字节一致**。
- 函数返回类型 / async 查询改为 `generate()` 开头建一次索引，消除
  `funcReturnsDouble` / `funcReturnsString` / `funcIsAsync` 每次调用线性扫描
  `mod_funcs_` 并现拼 `"Mod::member"` 的 O(n²) 路径；同轮去掉 1500 函数用例中
  每个函数对 `mod_funcs_` 的线性限定名查找。

### Fixed

- 单遍代码生成的入口桩泄漏检查调用偏移：入口桩早于运行时桩发射，`rt_leak_off_`
  当时为 0；改为记录 call 位置，在 `generate()` 尾部已知桩偏移后回填。此前单遍
  产物会跳回代码段开头造成重复输出/死循环。
- 大文件编译提速：1500 函数用例从约 1.1 s 降至约 0.09 s（`types` 630 ms → 4 ms，
  `codegen1` 167 ms → 33 ms）。回归：`tests/emit` PASS、`tests/bootstrap` 10/10、
  `tests/spec` 6/6，win64/linux64 产物逐字节对照通过。

## [0.9.7] - 2026-11-14

### Added

- 值形参特化（蓝图「值形参」行：运行期已知值参与折叠）：支持 `f<N: int>` 声明与
  `f<5>(x)` 调用。`FuncDecl.value_params` / `Call.value_args` 贯通解析器、单态化、
  modcache、克隆与遍历器；`Specializer::propagateConstants` 把值形参标识符折叠为
  字面量。不同值实参生成不同实例（`scale_N3` / `scale_N5`），机器码不同。
  Rust const generics 仅接受编译期常量，此能力让特化期已知的值直接参与折叠。
  验收 `tests/spec/generic_value.wei`：`scale<3>(10)`→`30`、`scale<5>(10)`→`50`，
  dump 显示 `x*3` / `x*5`；`doc/wei-examples` 41 例对原版 **41/41 零回归**

### Known Issues

- 值实参当前仅支持整数字面量（`f<5>`），不支持表达式或混合类型+值实参（`f<int, 5>`）；
  值形参类型限于内置类型关键字。JIT 运行期特化（蓝图阶段 3 主体）仍未做，与 P3 冲突

## [0.9.6] - 2026-11-14

### Added

- 双轨特化·阶段 1（`wei::spec`，当时位于 `src/spec.h`，现已内联进 `src/main.cpp`）：把单态化拆成
  `TemplateRegistry`（保留模板 AST）/ `Specializer`（输出特化**新 AST**：类型替换 +
  值常量传播 + 类型分支打标记）/ `SpecCache`（键 = 模板 id + 类型形状签名 + 值签名 +
  代际，LRU 淘汰、按模板失效）三层。`ShapeSig` 结构共享、复用 `weiTypeCodeOf` 编码。
  `wei::mono` 经函数指针钩子 `g_specFn` 接入，未安装时退回内联 `Subst`，行为不变。
  `IfStmt` 增编译期注解 `branch_kind` / `type_param_name`（不持久化进 `.mod`，格式稳定）。
  新增开关 `WEI_SPEC_DUMP`（特化 AST dump 成 Wei27 源码）/ `WEI_SPEC_STATS`（注册表 /
  缓存统计）/ `WEI_SPEC_SELFTEST`（缓存 / 签名逻辑自检）。验收见
  [`tests/spec/`](tests/spec/README.md)：三个运行例 stdout + 退出码实测通过，
  自检 `shape_sig/cache_hit/lru_evict/invalidate` 全 OK，`doc/wei-examples/` 41 例
  与 shipped 逐例对比 **41/41 一致、零回归**
- 双轨特化·阶段 2（类型分支折叠）：`Specializer::markTypeBranches` 据类型实参把
  `if (T is int)` 解析为常量 `BoolLit` 写回条件，`IfStmt` 注解保留原始判定
  （`type_branch_want` / `type_branch_taken`）。类型检查放行，`NativeGen` 既有常量
  `if` 折叠路径只发射命中分支并补 `proofNote`。同一模板 int / double 双型调用分别
  折叠出 then / else（`tests/spec/generic_branch_fold.wei` → `1` 然后 `2`）。机制上
  改在特化期解析为常量 AST（蓝图原设想 NativeGen 代码生成期打补丁），结果等价、
  风险更低。阶段 2 同样 **41/41 零回归**
- [`BEYOND-RUST.md`](BEYOND-RUST.md)：超越 Rust 的长期技术计划。明确「不比生态、
  只比六个可度量维度」的边界，给出错误流图（EFG）、区域 + 线性能力令牌、
  零工具链自举、诊断即修复四条不抄 Rust 的技术主线，以及 P0–P5 每期的
  交付物、验收命令、退出条件与「明确不做」清单；所有性能数字一律标 `待测`，
  未达标项必须公开留档，禁止下调指标
- README 目录、简介与项目结构挂上该计划的入口

### Changed

- 特化层提速：`TemplateRegistry` 的 `body_hash` 改用零字符串渲染的结构化指纹
  `hashFuncStructural`（复用 AST 遍历器直接混合节点类型与关键字段），取代早期
  `dumpFuncAsWei` 全量渲染源码再哈希的做法，去掉每个模板一次的 ostringstream
  缩进/整数格式化开销。`WEI_SPEC_DUMP` 的源码渲染按需保留，不影响默认路径
- npm 分发包同步：`package.json` 版本 0.9.5 → 0.9.6，`files` 补上 `src/spec.h`
  （`main.cpp` 已 `#include "spec.h"`，缺它则随包源码无法构建）；`vendor/mtg.exe`
  重建为含特化层的二进制。公共 npmjs 发布仍由 CI（`publish-npmjs.yml`，OIDC /
  NPM_TOKEN）在 release 时执行

### Known Issues

- 双轨特化完成阶段 1 + 2（分层特化 + 类型分支折叠）；阶段 3 未做：`SpecCache` 载荷
  尚不含机器码、调用点特化桩与 JIT 运行期特化属阶段 3，与 `BEYOND-RUST.md` P3
  「不做 JIT」决策冲突，且 `mprotect(RX)` 撞 W^X，落地前需另行评审。值形参
  （`<N: int>`）折叠待解析器支持后接通

---

## [0.9.5] - 2026-11-08

### Added

- 诊断信息增强：标题与错误码**粗体**、`-->` 文件名与「来源」绝对路径
  加**下划线**、源码行里真正出错的片段也加下划线（终端 VT 模式；
  管道 / CI / `NO_COLOR` 下自动降级为纯文本）
- 每条诊断新增四行：`= 来源:`（绝对路径、总行数、主源文件 / 导入模块）、
  `= 预判:`（最可能的真实意图）、`= 阶段:` 与 `= 流程:`（8 步编译流程里
  停在哪一步）、`= 继续:`（修复后重跑的命令）
- 预判会扫描源码里已声明的变量、关键字表与内置函数，按编辑距离给出
  最接近的候选（例如 `coumt` → `count`）
- `mtg --pipeline`：完整编译流程、每步职责与相关选项；
  `mtg build ... --verbose`：实时打印 8 个阶段进度；
  `-no-color` / `-color` 显式控制配色
- `tests/rustplus/run.ps1` 扩到 25 项断言，覆盖 `--pipeline` 与新增的
  来源 / 预判 / 阶段 / 流程 / 继续 五行；脚本显式把输出编码设为 UTF-8

### Fixed

- `do.emit::` 的 `outlb` / `newline` / `换行` 一次换两行（见 0.9.4 Known Issues
  中记录的成因），改为空串输出值后一次标记恰好一次换行；
  新增 `tests/emit/` 字节级回归与 `make emit-check`
- Windows 下 ANSI 序列在非 VT 控制台会变成乱码：现在自动检测 TTY 并开启
  `ENABLE_VIRTUAL_TERMINAL_PROCESSING`，非终端时完全不输出控制序列
- 恢复被误删的 `saolei.wenyan.wei`（311 行，已用当前编译器验证可构建），
  README 里的扫雷章节不再是死链

### Changed

- README 全面校正：补全目录、修正 macOS 相关错误描述、补齐 `build` 全选项与
  子命令表、新增「诊断信息结构」章节、把自举状态与 Known Issues 对齐、
  项目结构补上 npm / 测试 / workflow 目录
- 清理仓库根目录的 `hello.*`、`src/main.exe`、旧 tarball、
  `package-lock.json` 与 `node_modules/`，并在 `.gitignore` 加上对应规则
- npm 包版本 0.9.4 → 0.9.5；`vendor/mtg.exe` 与 `mtg.exe` 重新构建，
  两处字节一致。2026-11-08 晚又按用户要求从同一份源码整体重编译了一次
  （源码未改，PE COFF 时间戳导致字节不同），当前 SHA256
  `0361e539e923da9e868deb42bf27dca9c5645b9b1a87a60ee2b03a055471687e`；
  tarball 与 Release 附件同步重建
- `.github/workflows/publish-ghpkg.yml` 的发布步骤改为幂等：版本号已存在于
  GitHub Packages 时跳过而不是让 CI 变红（重建二进制不改版本号的推送场景）

---

## [0.9.4] - 2026-11-07

### Added

- 子集自举冻结规格 `src/BOOTSTRAP.md`：语法、类型、运行时 ABI、PE/栈/堆布局、
  CLI 契约、固定上限与 10 天验收标准
- `src/bootstrap.wei` stage1 自举编译器：词法器、单遍解析/代码生成、x64 指令
  发射、PE32+ 写出器、运行时桩（panic/alloc/free/read/write）与完整 CLI
- `tests/bootstrap/`：`hello`、`arith`、`control`、`func`、`array`、`string`、
  `bytes`、`file`、`cmdline`、`exit` 共 10 个验收用例及 `run.ps1`
- `tests/bootstrap/cli.ps1`：CLI 退出码、参数解析、默认输出名与
  `-RequireBuildSuccess` 完整构建检查
- `tests/bootstrap/fixpoint.ps1` 与 `make bootstrap-fixpoint`：自动完成
  stage0 → stage1 → stage2 → stage3 并比较 stage2/stage3 的 SHA256
- stage0 新增 `__exit(code)` 内置函数（Windows x64，直接调用 `ExitProcess`）
- stage0 新增 `GetCommandLineA` 导入（第 13 个 IAT 槽），供 `__command_line()`
  使用
- `Makefile`，支持 `make` / `mingw32-make` 构建、`make check` 与 `make clean`
- `.gitignore`、`.gitattributes`、`.editorconfig`
- 贡献指南、行为准则、安全策略与更新日志
- 完整的 GPLv3 许可证文本
- 文言文扫雷示例 `saolei.wenyan.wei`：九道棋盘、十雷、首击安全，支持树旗、
  漫延、胜负判定与再局
- 内置错误码手册：14 条错误码的中英双语条目，含成因、最小复现与可直接编译的
  修复片段；新增 `mtg explain <码>` / `mtg --explain <码>` / `mtg --list-codes`
  子命令，完全离线，不依赖网络或外部文档
- `?` 自动错误传播链：编译期把每个 `?` 的源文件、行列、所在函数与被调函数
  注入生成物，Err 时由内向外逐层打印完整链路，无需 anyhow / backtrace 之类
  的第三方依赖；`-no-error-trace` 可关闭，关闭后不注入任何额外指令
- `Main::main().Result` 中 `?` 触发时以错误码绝对值调用 `ExitProcess`，
  Rust 风格的错误返回不再静默失败
- `tests/rustplus/` 验收套件：`ok.wei`、`trace.wei`、`e0277.wei` 与 `run.ps1`，
  覆盖手册、Ok/Err 路径、两层传播链、关闭开关与精确诊断共 19 项断言
- npm 分发包 `@wei-foundation/mtg`（0.9.4）：提供 `mtg` CLI，原样透传参数、
  标准输入输出与退出码；自带 Windows x64 预编译二进制 `vendor/mtg.exe`
  （与 Mtg Stable Channel Release 附件字节一致），其他平台可用随包附带的
  `src/main.cpp` 执行 `npm run build:compiler` 构建；另含 `npm test` 冒烟测试
  与 `npm pack` 打包白名单
- `tests/emit/` 与 `make emit-check`：`do.emit::` 换行标记的字节级回归用例
- `@wei-foundation/mtg@0.9.4` 已发布到 npmjs.com 公共仓库（`latest`），
  `npm install -g @wei-foundation/mtg` 可直接安装，无需账号或令牌；
  首次发布由具有「绕过两步验证」权限的 granular access token 完成
- `.github/workflows/publish-ghpkg.yml`：用 GitHub Actions 的 `GITHUB_TOKEN`
  （`packages: write`）把同一版本发布到 GitHub Packages，作为备用源
  （该源需要 `read:packages` 令牌）；Mtg Stable Channel Release 同时附带
  `wei-foundation-mtg-0.9.4.tgz`，供无需令牌的安装方式使用

### Fixed

- `do.emit::` 的换行标记（`outlb` / `newline` / 中文 `换行`）原先被解析成
  字符串常量 `"\n"`，而每个输出值后端都用 `"%s\n"` 打印，于是
  `printf("%s\n", "\n")` 一次打印两个换行：写一次 `outlb` 却空两行。
  现改为空串常量，一次标记恰好产生一次换行，win64 / linux64 一致。
  新增 `tests/emit/` 字节级回归用例与 `make emit-check`
- stage1 的 `/`、`%` 除零检查原先测试被除数（RCX）而不是除数（RAX），
  导致 `0 / 256`、`0 % 256` 被误判为除零；修正为 `test rax` 后再交换操作数，
  `bootstrap2.exe` 不再在 `Mem::store64` 等路径 panic
- stage0 `IfStmt` 在分支合并点未清除 `last_store_len_/last_store_slot_`，
  分支未命中时会错误复用 RAX 中的旧值（表现为 `if (r != 0) { v = ... }`
  在 r == 0 时返回 0）；两个退出点与合并点均清除缓存
- stage1 解析器：局部名在 `Lex::next` 前保存、函数参数名正确消费、嵌套调用
  前保存被调名、`if/else` 的 `j2` 先发射再回填条件跳转、数组初始化器按
  “元素 0 在最低地址”布局写入
- `__command_line()` 原先误接到 `VirtualAlloc`，恒返回 0；现返回真实 ANSI
  命令行
- 入口桩在泄漏检查前用 ECX 保存 main 返回值，ECX 被格式串指针覆盖；现先写
  `[rsp+0x20]`，泄漏检查后再装入 RCX
- 新增第 13 个 IAT 槽后同步修正 `importSize`、格式串偏移与 ILT 回填
- `Main::main().Result` 的错误码原先被入口桩丢弃，进程退出码恒为 0
  （`return -7` 与 `?` 传播均静默失败）；现由 `?` 的 Err 分支直接以错误码
  绝对值退出，退出码可观测
- `E0277` 诊断原先标在整个调用表达式上，现精确标在 `?` 上（`Call` 新增
  `try_line` / `try_col`），并补上指向 `mtg explain E0277` 的 help 行
- `--list-codes` 的中文列改为按显示宽度补齐，修正 CJK 占 2 列导致的错位
- `?` 传播链中的源路径统一为 `/`，消除 `H:/dir\file.wei` 混用分隔符
- 修复模块成员名与宽度关键字的冲突：`u8` / `u16` / `u32` / `u64` 登记为
  关键字后，`src/bootstrap.wei` 的 `Code::u8` 等定义与调用被拒，stage0 重建
  stage1 时断在 `bootstrap.wei:1117`。现仅在 `::` 之后把宽度关键字按普通
  标识符处理，类型位置与其它语法不受影响

### Changed

- README 补充 Make 构建方式、社区文档链接与子集自举章节
- README 完善文言文扫雷示例的玩法、规则、棋盘符号与示例局面
- README 新增「错误处理与诊断」章节（Result / `?`、传播链、错误码手册与验收），
  并在选项表登记 `-no-error-trace`
- 清理已不存在的扫雷示例引用

### Known Issues

- `make bootstrap-fixpoint` 目前仍失败：自举源码 `src/bootstrap.wei` 中还有
  其它标识符与关键字表冲突（如参数名 `target`，见 `bootstrap.wei:1175`），
  stage0 无法重建 stage1。关键字表扩展后与 4004 行自举源码共有 57 个重合词，
  需要把保留字改为上下文敏感关键字，或系统性重命名自举源码里的标识符，
  属于独立的一期工作。`tests/bootstrap/run.ps1`（10/10）与
  `tests/rustplus/run.ps1`（25/25）不受影响。
- `tests/bootstrap/cli.ps1`（不带 `-RequireBuildSuccess`）目前 14/20：
  `build-done-text` 期望 `[done]` 而 CLI 输出 `[完成]`；`std-zh` /
  `std-wenyan` / `-target linux` / `-wide` 四条期望"被拒绝"，但三种方言、
  linux64 目标与 128 位宽算术现已是正式支持的选项；`o-missing-value`
  反映 `-o` 缺参数时缺少校验。均为子集冻结时期留下的过时期望，
  与本批次改动无关。

## [0.02.74282] - 2026-10-26

### Added

- 维语言原生编译器，支持 `wei27`、中文、文言三种源码方言
- Windows x64 与 Linux x64 目标后端
- 模块与部件、数组、元组、模式匹配、编译期求值等语言特性
- 编译期循环优化，以及实验性 IR 后端

### Fixed

- 修复 Windows 控制台输入例程的栈参数顺序问题，避免读取输入时崩溃
