#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""IRB bootstrap driver — 临时调度器。
注意: 规范铁律第3条要求 Runner 100% 用 Wei 写。当前 Wei 缺 std::fs/std::process/
std::hash/std::coro, 暂以本 driver 摸底真实能力, 待标准库补齐后改写为纯 Wei。
本 driver 只做调度与判定, 不伪造任何结果。"""
import os, subprocess, tempfile, json, sys

ROOT = os.path.dirname(os.path.abspath(__file__))
MTG = os.path.join(os.path.dirname(os.path.dirname(ROOT)), "mtg.exe")

# (id, 源码片段, 期望 stdout)
PROBE = [
    ("EXP-001-add",      "do.emit::2 + 3;",              "5"),
    ("EXP-002-sub",      "do.emit::10 - 4;",             "6"),
    ("EXP-003-mul",      "do.emit::6 * 7;",              "42"),
    ("EXP-004-div",      "do.emit::20 / 4;",             "5"),
    ("EXP-005-mod",      "do.emit::17 % 5;",             "2"),
    ("EXP-006-pow",      "do.emit::2 ^ 10;",             "1024"),
    ("EXP-007-float",    "do.emit::1.5 + 2.5;",          "4"),
    ("EXP-011-bitand",   "do.emit::6 & 3;",              "2"),
    ("EXP-012-bitor",    "do.emit::6 | 3;",              "7"),
    ("EXP-013-bitxor",   "do.emit::6 ^ 3;",              "5"),
    ("EXP-014-bitnot",   "create.int a = 0; do.emit::~a;", "-1"),
    ("EXP-015-shl",      "do.emit::1 << 4;",             "16"),
    ("EXP-016-shr",      "do.emit::16 >> 2;",            "4"),
    ("EXP-017-lt",       "do.emit::2 < 3;",              "1"),
    ("EXP-018-gt",       "do.emit::5 > 9;",              "0"),
    ("EXP-019-le",       "do.emit::3 <= 3;",             "1"),
    ("EXP-021-eq",       "do.emit::4 == 4;",            "1"),
    ("EXP-022-ne",       "do.emit::4 != 4;",            "0"),
    ("EXP-025-andand",   "do.emit::1 && 0;",             "0"),
    ("EXP-026-oror",     "do.emit::1 || 0;",             "1"),
    ("EXP-027-ternary",  "do.emit::(1 ? 2 : 3);",        "2"),
    ("EXP-029-inc",      "create.int a = 1; a++; do.emit::a;", "2"),
    ("EXP-030-pluseq",   "create.int a = 1; a += 5; do.emit::a;", "6"),
    ("EXP-030-negmod",   "do.emit::-7 % 3;",             "-1"),
]

def build(cid, body):
    src = "create.mod Main::main() {\n    " + body + "\n}\n"
    td = tempfile.mkdtemp(prefix="irb_probe_")
    w = os.path.join(td, "case.wei")
    exe = os.path.join(td, "case.exe")
    with open(w, "w", encoding="utf-8") as f:
        f.write(src)
    p = subprocess.run([MTG, "build", w, "-o", exe, "-no-error-trace", "-no-color"],
                       capture_output=True, text=True, timeout=10)
    return p, exe, src

def run(exe):
    p = subprocess.run([exe], capture_output=True, text=True, timeout=10)
    return p

def main():
    out = []
    for cid, body, exp in PROBE:
        rec = {"id": cid, "expected": exp}
        try:
            cp, exe, src = build(cid, body)
            if cp.returncode != 0 or not os.path.exists(exe):
                rec["status"] = "COMPILE_FAIL"
                rec["detail"] = (cp.stdout + cp.stderr).strip()[:160]
                out.append(rec); continue
            rp = run(exe)
            actual = rp.stdout.strip()
            rec["actual"] = actual
            rec["exit"] = rp.returncode
            rec["status"] = "PASS" if actual == exp else "FAIL"
        except Exception as e:
            rec["status"] = "ERROR"
            rec["detail"] = str(e)[:160]
        out.append(rec)
        print("%-18s %-12s exp=%-6s got=%s" % (
            rec["id"], rec["status"], exp, rec.get("actual", rec.get("detail", ""))[:40]))
    with open(os.path.join(ROOT, "probe-results.json"), "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=2)
    from collections import Counter
    c = Counter(r["status"] for r in out)
    print("\n== 汇总: %s ==" % dict(c))

if __name__ == "__main__":
    main()
