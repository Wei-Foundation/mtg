# IronResponseBench-D324-2026 (IRB) · Wei Native 实现

系统级编程语言一致性测试集的 Wei 语言落地。测试集本体与规则见对话中的 IRB v1.0 规范。

## 重要: 当前是部分实现(诚实声明)

本仓库**不是** 324 项全部完成的 IRB。当前状态见 `STATUS.md`:
- 已实现执行器并跑通: EXP(30) / CTL(13) / FN(10), 共 53 项
- 尚未实现执行器: 其余 12 类(LEX/SYN/TYP/MEM/MOD/COR/OPT/CG/LNK/ERR/BOOT/PERF), 记为 NOT-RUN
- 结果: PASS 37 / FAIL 3 / XFAIL 13
- 发现 2 类真实静默错误, 详见 `STATUS.md` §4

铁律遵守: 不放宽断言、不注释检查、不把 XFAIL 伪装成 PASS、不把 NOT-RUN 算成 PASS。

## 目录结构

```
ironresponsebench-d324-2026/
├── README.md              # 本文件
├── STATUS.md              # 由 bootstrap/gen_status.py 自动生成
├── runner/
│   ├── judge.wei          # 100% Wei 判定核心(已验证可编译, 输出 0/1)
│   └── adapters/          # 预留: wei_gen/cpp_gen/rust_gen
├── cases/<类别>/<NNN-slug>/
│   ├── meta.toml          # 规范字段
│   ├── spec.md            # 语义规约
│   ├── gen.wei            # Wei 测试代码
│   └── expected.stdout    # 确定性期望
├── expected/              # 预留期望快照
└── bootstrap/             # 临时调度层(因 Wei 无 std 库, 见下)
    ├── probe.py           # 能力探测
    ├── run_irb.py         # 执行器v2: EXP/CTL/FN 生成+运行+判定
    ├── gen_status.py      # STATUS.md 生成器
    ├── irb-results.json   # 原始结果
    └── probe-results.json # 能力探测原始结果
```

## 为什么有 bootstrap/ 目录(铁律第 3 条的合规缺口)

规范铁律第 3 条要求 Runner 100% 用 Wei 编写。经代码核查, **当前 Wei 不具备必要条件**:
- 无 `std::fs`: 无法遍历目录、读取 `meta.toml`/`expected.stdout`
- 无 `std::process`: 无法调用 `mtg`/`gcc`/`rustc` 并捕获 stdout/stderr/exit_code
- 无 `std::hash`: 无法对 BOOT 类二进制算 SHA-256
- 无 `std::coro`: 无法并发执行 324 个测试点

因此采取**分层折中**并明确标注:
- **判定核心** `runner/judge.wei`: 100% Wei 实现, 提供 `Judge::eq`, 已编译验证
- **调度层** `bootstrap/run_irb.py`: 承担文件遍历、进程调用、stdout 比对

这不是合规, 是**已记录的缺口(RUNNER-XFAIL)**。待 Wei 补齐标准库后, 应将调度层改写为纯 Wei。

## 如何运行

```bash
cd ironresponsebench-d324-2026/bootstrap
python run_irb.py          # 生成并执行 EXP/CTL/FN, 写 irb-results.json
python gen_status.py       # 由结果生成 STATUS.md(打印到 stdout)
```

## 期望值纪律

- 所有 `expected.stdout` 来自语言语义规约, 不从运行结果反推
- 编译失败 = FAIL; 运行不符 = FAIL; 语言缺失特性 = XFAIL(带缺口 + 源码位置)
- 未实现执行器的类别 = NOT-RUN, 不等于 PASS

## 与 BEYOND-RUST.md 的关系

`../BEYOND-RUST.md` 记录了 MTG 的设计目标与现状(自举未闭环、性能对照等)。IRB 是其一致性验证工具: BEYOND-RUST 提出目标, IRB 用确定性用例验证是否达成。BOOT 类受阻于该文件 `:56` 记录的 57 个保留字冲突。
