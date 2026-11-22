# 更新日志

本项目遵循 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/) 的格式，版本号沿用编译器 `--version` 输出的版本号。

## [未发布]

### Added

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
