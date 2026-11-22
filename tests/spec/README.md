# 双轨特化 · 阶段 1 + 2 + 值形参 验收（wei::spec）

关联：`BEYOND-RUST.md`、`src/spec.h`、`src/main.cpp`（`wei::mono` 接入点）。
状态：阶段 1（分层特化）+ 阶段 2（类型分支折叠）+ 值形参特化已落地并实测通过；
阶段 3 主体（JIT 运行期特化）未做。

## 1. 这一阶段做了什么

把原本内联在 `wei::mono` 的单态化拆成三层可组合结构，为 AOT + JIT 双轨铺路：

| 层 | 结构 | 职责 |
| --- | --- | --- |
| 1 | `TemplateRegistry` / `TemplateDecl` | 保留模板 AST，登记 qualname / 形参 / 结构哈希 / 代际 |
| 2 | `Specializer` | 输入模板 AST + 实参，输出**新 AST**（类型替换 + 值常量传播 + 类型分支打标记） |
| 3 | `SpecCache` / `SpecKey` / `ShapeSig` | 键 = 模板 id + 类型形状签名 + 值签名 + 代际；LRU 淘汰、按模板失效 |

接入方式：`wei::mono` 暴露函数指针钩子 `g_specFn`，`src/spec.h` 在包含后安装。
未安装时退回内联 `Subst`，行为与历史逐字节一致。`IfStmt` 增加编译期注解
`branch_kind` / `type_param_name`，由 `markTypeBranches` 推导。

## 2. 边界（硬性，未越界）

- `Specializer` 输出 `FuncDecl`（新 AST），**不是机器码**；机器码仍由 `NativeGen` 发射。
- `branch_kind` 是特化产物而非源码语义，每次特化重新推导，**不持久化进 `.mod`**，
  故 modcache 编解码未改、`.mod` 格式稳定。
- 不引入 JIT、不 `mprotect`、不写可执行内存。JIT 轨属阶段 3，且与 `BEYOND-RUST.md`
  P3「不做 JIT」的现行决策冲突，落地前需另行评审。
- `SpecCache` 真实参与键控与命中统计，但载荷 `NativeCodeBlock` 尚不含机器码
  （native 特化属阶段 3）。自检验证的是缓存键控 / LRU / 失效逻辑本身。

## 2.5 阶段 2：类型分支折叠

`Specializer::markTypeBranches` 据类型实参把 `if (T is int)` 解析为常量 `BoolLit`
写回 `cond`，并在 `IfStmt` 注解里保留原始判定（`type_param_name` / `type_branch_want` /
`type_branch_taken`）。解析为常量后：

- 类型检查不再把值位置的 `T` 当未声明标识符（看到的是 `if (true/false)`）；
- `NativeGen` **既有**的常量 `if` 折叠路径（`BoolLit` 条件只发射命中分支）自然完成
  折叠，无需新增 codegen 路径；命中分支补一条 `proofNote` 供 `-g` 审计。

机制取舍：蓝图原设想由 `NativeGen` 持特化上下文在代码生成期打跳板补丁（含 int3 死分支
标记）；此处改在特化期解析为常量 AST，结果等价、风险更低，特化 AST 仍可 dump 出折叠
决策（`[spec] T is int -> then/else`）。同一模板用 int / double 两型调用，分别折叠出
then / else，机器码不同（见 `generic_branch_fold.wei`）。

## 2.6 值形参特化（`<N: int>`）

支持值形参声明 `f<N: int>` 与值实参调用 `f<5>(x)`。`FuncDecl.value_params` /
`Call.value_args` 贯通解析器、单态化、modcache、克隆与遍历器；单态化把值实参计入
实例名（`scale_N3` / `scale_N5`），`Specializer::propagateConstants` 把值形参标识符
折叠为字面量。`generic_value.wei`：`scale<3>(10)`→`30`、`scale<5>(10)`→`50`，dump
显示 `x*3` / `x*5`。这是蓝图对比表「值形参」行——Rust const generics 仅接受编译期
常量，此处让特化期已知的值参与折叠。

限制：值实参仅整数字面量；不支持表达式值实参或混合类型+值实参（`f<int, 5>`）；
值形参类型限内置类型关键字。JIT 运行期特化（蓝图阶段 3 主体）仍未做。

## 3. 用例与实测期望

| 文件 | 验证点 | 命令 | 期望 stdout | 退出码 |
| --- | --- | --- | --- | --- |
| `generic_id.wei` | 单类型参数特化 | `mtg build generic_id.wei -o a.exe && a.exe` | `42` | 0 |
| `generic_multi.wei` | 多类型参数 + 多模板 | 同上 | `7` 然后 `99` | 0 |
| `generic_nested.wei` | 嵌套泛型递归特化 | 同上 | `123` | 0 |
| `generic_branch.wei` | 类型分支折叠（int） | `mtg build generic_branch.wei -o a.exe && a.exe` | `1` | 0 |
| `generic_branch_fold.wei` | 同模板双型折叠 | `mtg build generic_branch_fold.wei -o a.exe && a.exe` | `1` 然后 `2` | 0 |
| `generic_value.wei` | 值形参特化 `<N: int>` | `mtg build generic_value.wei -o a.exe && a.exe` | `30` 然后 `50` | 0 |

`generic_branch_fold.wei` 是阶段 2 的核心验收：`pick<int>(5)` 折叠出 then（`1`），
`pick<double>(2.5)` 折叠出 else（`2`）。dump 应分别含 `[spec] T is int -> then` 与
`[spec] T is int -> else`，证明同一模板按类型实参折叠出不同分支。

## 4. 环境开关

| 变量 | 作用 |
| --- | --- |
| `WEI_SPEC_DUMP=1` | 每个特化实例 dump 成 Wei27 源码到 stderr（含分支注解） |
| `WEI_SPEC_STATS=1` | monomorphize 结束打印注册表 / 缓存统计到 stderr |
| `WEI_SPEC_SELFTEST=1` | 跑缓存 / 形状签名逻辑自检（命中 / LRU / 失效 / 结构共享） |

## 5. 实测记录（2026-11-14，g++ 16.2.0，win64）

- 构建：`g++ -std=c++26 -O3 -Wl,--no-insert-timestamp -o mtg.exe src/main.cpp` 通过，无警告。
- 三个运行例 stdout 与退出码均符合 §3 期望。
- 阶段 2 折叠例：`generic_branch.wei` → `1`（rc=0）；`generic_branch_fold.wei` → `1` 然后
  `2`（rc=0）。dump：`pick<int>` → `if (true) { /* [spec] T is int -> then */`，
  `pick<double>` → `if (false) { /* [spec] T is int -> else */` —— 同模板双型折叠正确。
- 自检：`shape_sig=OK cache_hit=OK lru_evict=OK invalidate=OK (hits=3 misses=2 evictions=1)`。
- 回归：`doc/wei-examples/` 全 41 例，shipped 与新编译器逐例对比 stdout + 退出码，
  阶段 1 与阶段 2 均 **41/41 一致，零回归**（含 7 例两边同样构建失败，退出码一致）。
- 提速：`TemplateRegistry.body_hash` 由 `dumpFuncAsWei` 全量源码渲染改为零渲染的
  结构化指纹 `hashFuncStructural`（复用 AST 遍历器混合节点类型与关键字段），去掉
  每个模板一次的 ostringstream 缩进/整数格式化开销。
- 速度 A/B（`speed_ab_orig_vs_opt.json`，原版 vs 优化版，交替测量 N=30 抵消负载漂移）：
  hello/sum/squares/result-chain/generic-stress 中位数均落在 ~63 ms，B/A 在 0.96–1.01，
  **差异全在噪声内**。本环境编译时间被 ~63 ms 的 OS 地板（进程启动 + Defender 扫描
  生成 exe）主导，非编译器算法耗时；故阶段 1 + 提速相对原版**速度中性**，无可测 D1
  回归。结构化哈希是真实算法改进，量级在 OS 地板之下，不虚报加速。
- D1 杠杆（`doBuild` 二次 `generate`）已于 2026-11-15 安全消除：第一遍按
  `pe_data_rel_=0` 发射，数据区偏移确定后只回填依赖绝对地址的 disp32
  （`NativeGen::add_data_reloc` + `Target::addDataRelocDelta`），不再重发全部函数。
  hello/sum/squares/result-chain/generic_* 与 1500 函数大文件在 win64/linux64 下
  与双遍旧路径**逐字节一致**（`WEI_CODEGEN_2PASS=1` 可切回对照）。
  同一轮把 `funcReturnsDouble/String` / `funcIsAsync` 的每次线性扫 `mod_funcs_`
  改为 `generate()` 开头建一次索引：1500 函数用例的代码生成 167 ms → 33 ms，
  整次编译约 1.1 s → 0.09 s。

## 6. 复跑

```bash
# 构建
g++ -std=c++26 -O3 -Wl,--no-insert-timestamp -o mtg.exe src/main.cpp
# 运行例
mtg build tests/spec/generic_id.wei -o a.exe && ./a.exe        # 42
# 特化 dump + 统计 + 自检
WEI_SPEC_DUMP=1 WEI_SPEC_STATS=1 WEI_SPEC_SELFTEST=1 \
  mtg build tests/spec/generic_nested.wei -o b.exe
```

## 7. 下一阶段（未做）

- 阶段 3：调用点特化桩 + JIT 运行期特化，`SpecCache` 载荷接真实机器码。需先评审与
  P3「不做 JIT」决策的冲突，以及 `mprotect(RX)` 与 W^X 的矛盾。
- 值形参已支持整数字面量（见 §2.6）；表达式值实参、混合类型+值实参待扩展。