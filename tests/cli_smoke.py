#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""mtg 命令行接口冒烟测试：帮助、用法错误与显式目标平台。

用法：python tests/cli_smoke.py [编译器路径]
默认使用仓库根目录的 mtg.exe（Linux 下为 mtg）。只依赖标准库。
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MTG = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / ("mtg.exe" if os.name == "nt" else "mtg")
CASE = ROOT / "ironresponsebench-d324-2026" / "cases" / "EXP" / "001-整数加法" / "gen.wei"

passed = 0
failed = 0


def check(name, cond, detail=""):
    global passed, failed
    if cond:
        passed += 1
        print(f"PASS  {name}")
    else:
        failed += 1
        print(f"FAIL  {name}  {detail}")


def run(*args):
    return subprocess.run([str(MTG), *args], capture_output=True, timeout=30)


for flag in ("--help", "-h", "help"):
    r = run(flag)
    text = r.stdout.decode("utf-8", "replace")
    check(f"{flag} 退出码为 0", r.returncode == 0, f"rc={r.returncode}")
    check(f"{flag} 列出 build 选项", "-target <平台>" in text and "build 选项" in text)

r = run("build", "-o")
check("build -o 缺文件：退出码 2", r.returncode == 2, f"rc={r.returncode}")
check("build -o 缺文件：提示源文件位置", "缺少源文件参数" in r.stderr.decode("utf-8", "replace"))

r = run("build", "-o", "x.exe", "x.wei")
check("选项写在源文件前：退出码 2", r.returncode == 2, f"rc={r.returncode}")

if CASE.exists():
    r = run("build", str(CASE), "-target", "bogus")
    check("未知 target：退出码 2", r.returncode == 2, f"rc={r.returncode}")
    check("未知 target：列出可选值", "win64 / linux64" in r.stderr.decode("utf-8", "replace"))

    with tempfile.TemporaryDirectory() as td:
        out = Path(td) / "cli_smoke.exe"
        r = run("build", str(CASE), "-target", "win64", "-o", str(out))
        check("显式 -target win64 构建成功", r.returncode == 0, r.stderr.decode("utf-8", "replace")[:200])
        if out.exists():
            got = subprocess.run([str(out)], capture_output=True, timeout=10)
            check("生成物输出 5", got.stdout.decode("utf-8", "replace").strip() == "5")

print(f"\nCLI smoke: {passed} PASS / {failed} FAIL")
sys.exit(1 if failed else 0)
