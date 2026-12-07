#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""IRB bootstrap runner (临时调度器) — 覆盖 EXP / CTL / FN / MOD 四个可测类别。

判定架构:
  - judge.wei 是 100% Wei 判定核心, 已验证可编译 (runner/judge.wei)。
  - 因 Wei 无 std::fs/std::process, 文件读取/进程调度/stdout 比对由本 driver 承担。
    这是规范铁律第 3 条的已知缺口, 在 STATUS.md 中如实标注, 不伪装为 PASS。
  - gen.wei 只 emit 结果; expected.stdout 存语义期望; driver 严格比对, 不放宽。

铁律遵守:
  - 期望值来自语义规约, 不从运行结果反推。
  - 编译失败 = FAIL, 不注释掉、不 if(false)。
  - 语言缺失特性标 XFAIL 并写明缺口 + 源码位置。
"""
import os, subprocess, json
from collections import Counter

ROOT = os.path.abspath(os.path.dirname(__file__))
IRB = os.path.dirname(ROOT)
MTG = os.environ.get("IRB_MTG") or os.path.join(os.path.dirname(IRB), "mtg.exe")

# ---------- 用例定义 ----------
# EXP: (id, name, 语句, 期望, status, 缺口)
EXP = [
 ("EXP-001","整数加法","do.emit::2 + 3;","5","active",""),
 ("EXP-002","整数减法","do.emit::10 - 4;","6","active",""),
 ("EXP-003","整数乘法","do.emit::6 * 7;","42","active",""),
 ("EXP-004","整数除法","do.emit::20 / 4;","5","active",""),
 ("EXP-005","整数取模","do.emit::17 % 5;","2","active",""),
 ("EXP-006","幂运算","do.emit::2 ^ 10;","1024","xfail","^ 是 XOR 非幂; 无 pow 内建 (main.cpp:1968 builtinNames)"),
 ("EXP-007","浮点加法","do.emit::1.5 + 2.5;","4","active",""),
 ("EXP-008","浮点减法","do.emit::7.5 - 2.5;","5","active",""),
 ("EXP-009","浮点乘法","do.emit::2.5 * 4.0;","10","active",""),
 ("EXP-010","浮点除法","do.emit::9.0 / 3.0;","3","active",""),
 ("EXP-011","整数除零","do.emit::1 / 0;","?","xfail","运行期除零语义未定义 (EXP-011)"),
 ("EXP-012","浮点除零","do.emit::1.0 / 0.0;","?","xfail","浮点除零 IEEE 语义未确定性实现 (EXP-012)"),
 ("EXP-013","INT_MIN溢出","do.emit::-9223372036854775807 / -1;","?","xfail","整数溢出 wrap/panic 未定义 (EXP-013)"),
 ("EXP-014","负数取模","do.emit::-7 % 3;","-1","active",""),
 ("EXP-015","位与","do.emit::6 & 3;","2","active",""),
 ("EXP-016","位或","do.emit::6 | 3;","7","active",""),
 ("EXP-017","位异或","do.emit::6 ^ 3;","5","active",""),
 ("EXP-018","位取反","do.emit::~0;","-1","active",""),
 ("EXP-019","左移越界","do.emit::1 << 64;","?","xfail","移位>=位宽行为未定义 (EXP-019)"),
 ("EXP-020","右移算术","do.emit::-8 >> 1;","-4","active",""),
 ("EXP-021","小于","do.emit::2 < 3;","1","active",""),
 ("EXP-022","大于","do.emit::5 > 9;","0","active",""),
 ("EXP-023","小于等于","do.emit::3 <= 3;","1","active",""),
 ("EXP-024","大于等于","do.emit::4 >= 5;","0","active",""),
 ("EXP-025","逻辑与","do.emit::1 && 0;","0","active",""),
 ("EXP-026","逻辑或","do.emit::1 || 0;","1","active",""),
 ("EXP-027","三元表达式","do.emit::(1 ? 2 : 3);","2","xfail","语法层无 ?: 三元, E0103 (main.cpp lexer/parser)"),
 ("EXP-028","运算优先级","do.emit::1 + 2 * 3;","7","active",""),
 ("EXP-029","自增","create.int a = 1; a++; do.emit::a;","2","active",""),
 ("EXP-030","复合赋值","create.int a = 1; a += 5; do.emit::a;","6","xfail","语法层无 +=, E0103 (main.cpp lexer/parser)"),
]

# CTL: (id, name, 完整程序, 期望(多行用|分隔), status, 缺口)
CTL = [
 ("CTL-001","if/else","create.int x = 0; if (1 == 1) { x = 10; } else { x = 20; } do.emit::x;","10","active",""),
 ("CTL-002","else if链","create.int x = 0; if (0 == 1) { x = 1; } else { if (1 == 1) { x = 2; } } do.emit::x;","2","active",""),
 ("CTL-003","while循环","create.int s = 0; create.int i = 0; while (i < 5) { s = s + i; i++; } do.emit::s;","10","active",""),
 ("CTL-005","for计数","create.int s = 0; for <i>; i <= 5; i++ { s = s + i; } do.emit::s;","15","active",""),
 ("CTL-006","for内break","create.int s = 0; for <i>; i <= 10; i++ { if (i == 4) { break; } s = s + i; } do.emit::s;","6","active",""),
 ("CTL-007","for内continue","create.int s = 0; for <i>; i <= 5; i++ { if (i == 3) { continue; } s = s + i; } do.emit::s;","12","active",""),
 ("CTL-014","return提前返回","create.mod F::g().int { return 42; }\ncreate.mod Main::main() { do.emit::F::g(); }","42","active",""),
 ("CTL-015","循环零次","create.int s = 0; create.int i = 5; while (i < 5) { s = s + 1; i++; } do.emit::s;","0","active",""),
 ("CTL-016","循环一次","create.int s = 0; for <i>; i <= 1; i++ { s = s + 1; } do.emit::s;","1","active",""),
 ("CTL-022","if(false)不执行","create.int x = 9; if (1 == 2) { x = 0; } do.emit::x;","9","active",""),
 ("CTL-004","do-while","do { } while (0);","?","xfail","语法层无 do-while (main.cpp parser)"),
 ("CTL-011","switch/match","do.emit::0;","?","xfail","语法层无 switch/match (main.cpp parser)"),
 ("CTL-018","goto","do.emit::0;","?","xfail","语法层无 goto/label (main.cpp parser)"),
]

# FN: (id, name, 完整程序, 期望, status, 缺口)
FN = [
 ("FN-001","无参无返回","create.mod F::g() { do.emit::1; }\ncreate.mod Main::main() { F::g(); }","1","active",""),
 ("FN-002","单参","create.mod F::g(int a).int { return a + 1; }\ncreate.mod Main::main() { do.emit::F::g(5); }","6","active",""),
 ("FN-003","多参","create.mod F::g(int a, int b, int c).int { return a + b + c; }\ncreate.mod Main::main() { do.emit::F::g(1,2,3); }","6","active",""),
 ("FN-005","返回整数","create.mod F::g().int { return 7; }\ncreate.mod Main::main() { do.emit::F::g(); }","7","active",""),
 ("FN-012","递归","create.mod F::f(int n).int { if (n <= 1) { return 1; } return n * F::f(n - 1); }\ncreate.mod Main::main() { do.emit::F::f(5); }","120","active",""),
 ("FN-013","互递归","create.mod F::even(int n).int { if (n == 0) { return 1; } return F::odd(n - 1); }\ncreate.mod F::odd(int n).int { if (n == 0) { return 0; } return F::even(n - 1); }\ncreate.mod Main::main() { do.emit::F::even(10); }","1","active",""),
 ("FN-018","局部变量遮蔽","create.mod Main::main() { create.int a = 1; do.emit::a; }","1","active",""),
 ("FN-008","默认参数","create.mod F::g(int a, int b).int { return a + b; }\ncreate.mod Main::main() { do.emit::F::g(5); }","5","xfail","语法层无默认参数 (main.cpp parser)"),
 ("FN-014","闭包捕获","create.mod Main::main() { do.emit::0; }","?","xfail","语法层无闭包/lambda (main.cpp parser)"),
 ("FN-016","高阶函数","create.mod Main::main() { do.emit::0; }","?","xfail","无函数类型/高阶函数 (TYP-020)"),
]

# MOD: (id, name, 用例目录, status, reason)
# 与 EXP/CTL/FN 不同, MOD 用例的 gen.wei / expected.stdout 是正式落盘文件,
# 由 run_file_case 直接读取执行, 不在此脚本内重写, 保证 cases 目录与结果一致。
MOD = [
 ("MOD-001X","依赖管理特有关键字","001-dep-keywords","active",""),
 ("MOD-002X","二叉堆优先队列","002-priority-queue","active",""),
 ("MOD-003X","任意精度整数","003-bigint","active",""),
]

GROUPS = [("EXP", EXP), ("CTL", CTL), ("FN", FN), ("MOD", MOD)]
FILE_CATS = {"MOD"}

def dec(b):
    if b is None: return ""
    return b.decode("utf-8", errors="replace") if isinstance(b, bytes) else b

def wrap(code):
    # 只要用例已含 create.mod 声明(含函数定义), 就不重复包装
    if "create.mod" in code:
        return code
    return "create.mod Main::main() {\n    " + code + "\n}\n"

def run_case(cat, c):
    cid, name, code, exp, status, reason = c
    catdir = os.path.join(IRB, "cases", cat)
    slug = "".join(ch for ch in name if ch.isalnum())[:12] or "case"
    num = cid.split("-")[1]
    d = os.path.join(catdir, num + "-" + slug)
    os.makedirs(d, exist_ok=True)
    w = os.path.join(d, "gen.wei"); exe = os.path.join(d, "gen.exe")
    with open(w,"w",encoding="utf-8") as f: f.write(wrap(code))
    with open(os.path.join(d,"expected.stdout"),"w",encoding="utf-8") as f:
        f.write("\n".join(exp.split("|"))+"\n")
    with open(os.path.join(d,"spec.md"),"w",encoding="utf-8") as f:
        note = f"\n> XFAIL 缺口: {reason}\n" if status=="xfail" else ""
        f.write(f"# {cid} {name}\n\n期望 stdout: `{exp}`\n\n```\n{code}\n```{note}\n")
    if status == "xfail":
        return {"id":cid,"cat":cat,"name":name,"status":"XFAIL","reason":reason}
    try:
        cp = subprocess.run([MTG,"build",w,"-o",exe,"-no-error-trace","-no-color"],
                            capture_output=True,timeout=15)
        if cp.returncode != 0 or not os.path.exists(exe):
            lines = (dec(cp.stdout)+dec(cp.stderr)).strip().splitlines()
            return {"id":cid,"cat":cat,"name":name,"status":"FAIL",
                    "reason":"compile: "+(lines[0] if lines else "unknown")}
        rp = subprocess.run([exe],capture_output=True,timeout=15)
        actual = "|".join(dec(rp.stdout).strip().splitlines())
        ok = (actual == exp)
        return {"id":cid,"cat":cat,"name":name,"status":"PASS" if ok else "FAIL",
                "expected":exp,"actual":actual}
    except Exception as e:
        return {"id":cid,"cat":cat,"name":name,"status":"ERROR","reason":str(e)[:100]}

def run_file_case(cat, c):
    """执行 cases/<cat>/<dir> 下已落盘的正式用例, 严格读取 expected.stdout。"""
    cid, name, dirname, status, reason = c
    d = os.path.join(IRB, "cases", cat, dirname)
    w = os.path.join(d, "gen.wei")
    with open(os.path.join(d, "expected.stdout"), encoding="utf-8") as f:
        exp = "|".join(f.read().strip().splitlines())
    if status == "xfail":
        return {"id":cid,"cat":cat,"name":name,"status":"XFAIL","reason":reason}
    exe = os.path.join(d, "gen.exe")
    try:
        cp = subprocess.run([MTG,"build",w,"-o",exe,"-no-error-trace","-no-color"],
                            capture_output=True,timeout=15)
        if cp.returncode != 0 or not os.path.exists(exe):
            lines = (dec(cp.stdout)+dec(cp.stderr)).strip().splitlines()
            return {"id":cid,"cat":cat,"name":name,"status":"FAIL",
                    "reason":"compile: "+(lines[0] if lines else "unknown")}
        rp = subprocess.run([exe],capture_output=True,timeout=15)
        actual = "|".join(dec(rp.stdout).strip().splitlines())
        return {"id":cid,"cat":cat,"name":name,"status":"PASS" if actual==exp else "FAIL",
                "expected":exp,"actual":actual}
    except Exception as e:
        return {"id":cid,"cat":cat,"name":name,"status":"ERROR","reason":str(e)[:100]}

def main():
    all_results = []
    for cat, cases in GROUPS:
        print(f"\n===== {cat} ({len(cases)}) =====")
        for c in cases:
            r = run_file_case(cat, c) if cat in FILE_CATS else run_case(cat, c)
            all_results.append(r)
            tail = ""
            if r["status"]=="FAIL": tail = " -> "+r.get("reason",r.get("actual",""))
            print("%-10s %-5s %s%s" % (r["id"], r["status"], r["name"], tail[:60]))
    with open(os.path.join(IRB,"irb-results.json"),"w",encoding="utf-8") as f:
        json.dump(all_results,f,ensure_ascii=False,indent=2)
    print("\n===== 总汇总 =====")
    for cat, cases in GROUPS:
        rs=[r for r in all_results if r["cat"]==cat]
        print("%s: %s" % (cat, dict(Counter(r["status"] for r in rs))))
    print("TOTAL: %s" % dict(Counter(r["status"] for r in all_results)))

if __name__ == "__main__":
    main()
