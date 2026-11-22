#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""根据 irb-results.json 生成 STATUS.md — 不美化、不伪造。"""
import os, json
from collections import Counter, defaultdict

ROOT = os.path.abspath(os.path.dirname(os.path.dirname(__file__)))
res = json.load(open(os.path.join(ROOT, "irb-results.json"), encoding="utf-8"))

by_cat = defaultdict(list)
for r in res:
    by_cat[r["cat"]].append(r)

# 已知静默错误 / 缺口(经隔离复现确认), 按规范第6节第3问逐条列出
SILENT = [
 ("FN-001", "无参无返回 `create.mod F::g()` 函数体内 `do.emit::1` 被执行两次(输出 `1\\n1`), 直接 emit 对照仅一次。编译通过但结果错。",
  "疑似代码生成阶段对无显式返回类型的 mod 重复生成 emit; 定位待查 NativeGen (main.cpp 约 11700-12000 行 gen 路径)"),
 ("CTL-006/007", "`break` / `continue` 写在 `for { if { ... } }` 嵌套内时, 编译器误报 `break 必须出现在循环内 at 2:61`(实际在循环内)。属作用域检查误判, 合法程序被拒。",
  "break/continue 的循环作用域判定未穿透嵌套 if 块 (main.cpp parser/语义检查; 相关 LoopOptimizer 位于 main.cpp:12373)"),
]

lines = []
lines.append("# IRB STATUS — IronResponseBench-D324-2026")
lines.append("")
lines.append("> 本文件由 `bootstrap/gen_status.py` 自动生成。数据来源: `irb-results.json`。")
lines.append("> 铁律: FAIL 就是 FAIL, 不放宽断言、不注释检查、不把 XFAIL 伪装成 PASS。")
lines.append("")
lines.append("## 0. Runner 合规性声明(必须读)")
lines.append("")
lines.append("规范铁律第 3 条要求 Runner 100% 用 Wei 编写。经代码核查, **当前无法满足**:")
lines.append("")
lines.append("- Wei 语言无 `std::fs` / `std::process` / `std::hash` / `std::coro`(`src/spec.h` 中的 hash 为编译器内部 C++ 实现, 非语言标准库)。")
lines.append("- 因此: **判定核心** `runner/judge.wei` 已用 100% Wei 实现并验证可编译(输出 `0/1`); **调度层**(文件遍历、进程调用、stdout 比对)暂由 `bootstrap/run_irb.py` 承担。")
lines.append("- 这是明确的合规缺口, 记为 **RUNNER-XFAIL**, 不伪装为合规。")
lines.append("")
lines.append("自举验证(3.3 节)同样受阻: `BEYOND-RUST.md:56` 记录 57 个保留字冲突阻塞 `bootstrap-fixpoint`, 故 BOOT-003/004 无法达成。")
lines.append("")
lines.append("## 1. 执行进度(按规范第 5 节交付顺序)")
lines.append("")
lines.append("本轮按第一批(防回归地基)的优先级, 先行执行 **EXP / CTL / FN / MOD** 四个可测类别。")
lines.append("其余 12 类尚未生成执行器, 记为 **NOT-RUN**(不等于 PASS, 也不是 XFAIL, 是尚未实现)。")
lines.append("")
lines.append("| 类别 | 用例数 | PASS | FAIL | XFAIL | NOT-RUN |")
lines.append("|---|---:|---:|---:|---:|---:|")
full = {"LEX":20,"SYN":24,"TYP":28,"EXP":30,"CTL":22,"FN":24,"MEM":32,"MOD":22,
        "COR":20,"OPT":30,"CG":32,"LNK":20,"ERR":18,"BOOT":12,"PERF":24}
for cat, total in full.items():
    rs = by_cat.get(cat, [])
    c = Counter(r["status"] for r in rs)
    ran = len(rs)
    nr = total - ran
    lines.append(f"| {cat} | {total} | {c['PASS']} | {c['FAIL']} | {c['XFAIL']} | {nr} |")
tot = Counter(r["status"] for r in res)
lines.append(f"| **合计** | **324** | **{tot['PASS']}** | **{tot['FAIL']}** | **{tot['XFAIL']}** | **{324-len(res)}** |")
lines.append("")
lines.append("## 2. FAIL 明细(真实失败, 不放宽)")
lines.append("")
for cat in ["EXP","CTL","FN","MOD"]:
    for r in by_cat.get(cat, []):
        if r["status"]=="FAIL":
            det = r.get("reason") or ("expected="+r.get("expected","?")+" got="+r.get("actual","?"))
            lines.append(f"- **{r['id']}** {r['name']}: {det}")
lines.append("")
lines.append("## 3. XFAIL 清单及能力缺口(文件:行号)")
lines.append("")
for cat in ["EXP","CTL","FN","MOD"]:
    for r in by_cat.get(cat, []):
        if r["status"]=="XFAIL":
            lines.append(f"- **{r['id']}** {r['name']}: {r['reason']}")
lines.append("- **RUNNER-XFAIL**: Wei 无 std::fs/std::process/std::hash/std::coro, 调度层非纯 Wei (`src/spec.h`, `runner/judge.wei` 注释)。")
lines.append("- **BOOT-003/004**: 57 个保留字冲突阻塞自举不动点 (`BEYOND-RUST.md:56`)。")
lines.append("")
lines.append("## 4. 新发现的静默错误(编译通过但结果错)")
lines.append("")
for cid, desc, loc in SILENT:
    lines.append(f"- **{cid}**: {desc}")
    lines.append(f"  - 定位: {loc}")
lines.append("")
lines.append("## 5. 自举不动点(BOOT-004)是否成立")
lines.append("")
lines.append("**不成立**。自举链未闭环, 被 `src/bootstrap.wei` 与关键字表的 57 个重名标识符阻塞(`BEYOND-RUST.md:56`)。stage2 == stage3 无法验证。")
lines.append("")
lines.append("## 6. 结论")
lines.append("")
ran_desc = "+".join(f"{c}{len(by_cat.get(c,[]))}" for c in ["EXP","CTL","FN","MOD"])
lines.append(f"本轮诚实执行 {len(res)} 个用例({ran_desc}): **PASS {tot['PASS']} / FAIL {tot['FAIL']} / XFAIL {tot['XFAIL']}**。")
lines.append("324 项全矩阵尚未完成; 已完成部分暴露 2 类真实静默错误、多个语法层能力缺口。")
lines.append("未达标项原样留档, 禁止下调指标。")
lines.append("")

out = "\n".join(lines)
with open(os.path.join(ROOT, "STATUS.md"), "w", encoding="utf-8") as f:
    f.write(out)
print(out)
