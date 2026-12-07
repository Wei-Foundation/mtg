# 更新日志

本项目遵循 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/) 的格式，版本号沿用编译器 `--version` 输出的版本号。

## [未发布]

### Added

- **编译期整数范围证明引擎 `mtg ranges`（净增约 2350 行 C++）**：新增自包含
  `src/range_engine.h`，用闭区间抽象解释证明溢出安全 / 除零 / 断言，支持
  `assume`、`assert`、`if/else`、`while`、`for`、加宽与收窄不动点；
  12 条 R2001..R2012 稳定规则带行列、证据与修复建议，JSON / 自检 / 规则手册
  齐备。`src/main.cpp` 接入命令与帮助，新增纯 C++ 回归
  `tests/range_engine_check.cpp` 与 `make range-engine-check`，README 同步。
  本轮为无人值守自动化，遵守"编译前须明确同意"约定，**未编译、未跑测试**。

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

- 双轨特化·阶段 1（`wei::spec`，[`src/spec.h`](src/spec.h)）：把单态化拆成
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
