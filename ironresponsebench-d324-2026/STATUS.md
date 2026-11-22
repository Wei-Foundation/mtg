# IRB STATUS — IronResponseBench-D324-2026

> 本文件由 `bootstrap/gen_status.py` 自动生成。数据来源: `irb-results.json`。
> 铁律: FAIL 就是 FAIL, 不放宽断言、不注释检查、不把 XFAIL 伪装成 PASS。

## 0. Runner 合规性声明(必须读)

规范铁律第 3 条要求 Runner 100% 用 Wei 编写。经代码核查, **当前无法满足**:

- Wei 语言无 `std::fs` / `std::process` / `std::hash` / `std::coro`(`src/spec.h` 中的 hash 为编译器内部 C++ 实现, 非语言标准库)。
- 因此: **判定核心** `runner/judge.wei` 已用 100% Wei 实现并验证可编译(输出 `0/1`); **调度层**(文件遍历、进程调用、stdout 比对)暂由 `bootstrap/run_irb.py` 承担。
- 这是明确的合规缺口, 记为 **RUNNER-XFAIL**, 不伪装为合规。

自举验证(3.3 节)同样受阻: `BEYOND-RUST.md:56` 记录 57 个保留字冲突阻塞 `bootstrap-fixpoint`, 故 BOOT-003/004 无法达成。

## 1. 执行进度(按规范第 5 节交付顺序)

本轮按第一批(防回归地基)的优先级, 先行执行 **EXP / CTL / FN / MOD** 四个可测类别。
其余 12 类尚未生成执行器, 记为 **NOT-RUN**(不等于 PASS, 也不是 XFAIL, 是尚未实现)。

| 类别 | 用例数 | PASS | FAIL | XFAIL | NOT-RUN |
|---|---:|---:|---:|---:|---:|
| LEX | 20 | 0 | 0 | 0 | 20 |
| SYN | 24 | 0 | 0 | 0 | 24 |
| TYP | 28 | 0 | 0 | 0 | 28 |
| EXP | 30 | 23 | 0 | 7 | 0 |
| CTL | 22 | 8 | 2 | 3 | 9 |
| FN | 24 | 6 | 1 | 3 | 14 |
| MEM | 32 | 0 | 0 | 0 | 32 |
| MOD | 22 | 2 | 0 | 0 | 20 |
| COR | 20 | 0 | 0 | 0 | 20 |
| OPT | 30 | 0 | 0 | 0 | 30 |
| CG | 32 | 0 | 0 | 0 | 32 |
| LNK | 20 | 0 | 0 | 0 | 20 |
| ERR | 18 | 0 | 0 | 0 | 18 |
| BOOT | 12 | 0 | 0 | 0 | 12 |
| PERF | 24 | 0 | 0 | 0 | 24 |
| **合计** | **324** | **39** | **3** | **13** | **269** |

## 2. FAIL 明细(真实失败, 不放宽)

- **CTL-006** for内break: compile: H:\mtg\ironresponsebench-d324-2026\cases\CTL\006-for��break\gen.wei:2:61: break 必须出现在循环内 at 2:61
- **CTL-007** for内continue: compile: H:\mtg\ironresponsebench-d324-2026\cases\CTL\007-for��continue\gen.wei:2:60: continue 必须出现在循环内 at 2:60
- **FN-001** 无参无返回: expected=1 got=1|1

## 3. XFAIL 清单及能力缺口(文件:行号)

- **EXP-006** 幂运算: ^ 是 XOR 非幂; 无 pow 内建 (main.cpp:1968 builtinNames)
- **EXP-011** 整数除零: 运行期除零语义未定义 (EXP-011)
- **EXP-012** 浮点除零: 浮点除零 IEEE 语义未确定性实现 (EXP-012)
- **EXP-013** INT_MIN溢出: 整数溢出 wrap/panic 未定义 (EXP-013)
- **EXP-019** 左移越界: 移位>=位宽行为未定义 (EXP-019)
- **EXP-027** 三元表达式: 语法层无 ?: 三元, E0103 (main.cpp lexer/parser)
- **EXP-030** 复合赋值: 语法层无 +=, E0103 (main.cpp lexer/parser)
- **CTL-004** do-while: 语法层无 do-while (main.cpp parser)
- **CTL-011** switch/match: 语法层无 switch/match (main.cpp parser)
- **CTL-018** goto: 语法层无 goto/label (main.cpp parser)
- **FN-008** 默认参数: 语法层无默认参数 (main.cpp parser)
- **FN-014** 闭包捕获: 语法层无闭包/lambda (main.cpp parser)
- **FN-016** 高阶函数: 无函数类型/高阶函数 (TYP-020)
- **RUNNER-XFAIL**: Wei 无 std::fs/std::process/std::hash/std::coro, 调度层非纯 Wei (`src/spec.h`, `runner/judge.wei` 注释)。
- **BOOT-003/004**: 57 个保留字冲突阻塞自举不动点 (`BEYOND-RUST.md:56`)。

## 4. 新发现的静默错误(编译通过但结果错)

- **FN-001**: 无参无返回 `create.mod F::g()` 函数体内 `do.emit::1` 被执行两次(输出 `1\n1`), 直接 emit 对照仅一次。编译通过但结果错。
  - 定位: 疑似代码生成阶段对无显式返回类型的 mod 重复生成 emit; 定位待查 NativeGen (main.cpp 约 11700-12000 行 gen 路径)
- **CTL-006/007**: `break` / `continue` 写在 `for { if { ... } }` 嵌套内时, 编译器误报 `break 必须出现在循环内 at 2:61`(实际在循环内)。属作用域检查误判, 合法程序被拒。
  - 定位: break/continue 的循环作用域判定未穿透嵌套 if 块 (main.cpp parser/语义检查; 相关 LoopOptimizer 位于 main.cpp:12373)

## 5. 自举不动点(BOOT-004)是否成立

**不成立**。自举链未闭环, 被 `src/bootstrap.wei` 与关键字表的 57 个重名标识符阻塞(`BEYOND-RUST.md:56`)。stage2 == stage3 无法验证。

## 6. 结论

本轮诚实执行 55 个用例(EXP30+CTL13+FN10+MOD2): **PASS 39 / FAIL 3 / XFAIL 13**。
324 项全矩阵尚未完成; 已完成部分暴露 2 类真实静默错误、多个语法层能力缺口。
未达标项原样留档, 禁止下调指标。
