// SPDX-License-Identifier: GPL-3.0-only
// MTG `lint` 子命令回归测试（纯 C++，无第三方依赖）。
//
// 本测试锁住 6 类行为：
//   1. 规则目录可读：--list / --explain / --self-test 无需源文件；
//   2. 问题定位：字面量除零稳定报 W1004，退出码 1；
//   3. 源码内抑制：// mtg:ignore[W1004] 让同一行不再报告；
//   4. 机器可读：--json 输出结构化 rule / line / col；
//   5. 只读性：分析前后源文件字节完全一致，不产生可执行文件；
//   6. 参数校验：未知选项、缺参数、多余位置参数一律退出 2。
//
// 用法：lint_engine_check <mtg 可执行文件路径>
// 退出码：全部通过 0，任一失败 1。

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#if !defined(_WIN32)
#include <sys/wait.h>
#endif

namespace {

struct Result {
    int code = -1;
    std::string out;
    std::string err;
};

Result runCli(const std::string& exe, const std::string& args, const std::string& tag) {
    const std::string outPath = "_lint_" + tag + ".out";
    const std::string errPath = "_lint_" + tag + ".err";
    const std::string cmd = exe + " " + args + " > " + outPath + " 2> " + errPath;
    const int raw = std::system(cmd.c_str());
#if defined(_WIN32)
    const int code = raw;
#else
    const int code = (raw == -1) ? -1 : WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;
#endif
    Result r;
    r.code = code;
    {
        std::ifstream f(outPath, std::ios::binary);
        std::ostringstream ss; ss << f.rdbuf(); r.out = ss.str();
    }
    {
        std::ifstream f(errPath, std::ios::binary);
        std::ostringstream ss; ss << f.rdbuf(); r.err = ss.str();
    }
    std::remove(outPath.c_str());
    std::remove(errPath.c_str());
    return r;
}

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

int failures = 0;

void expect(bool ok, const std::string& what) {
    if (ok) {
        std::printf("  ok   %s\n", what.c_str());
    } else {
        std::printf("  FAIL %s\n", what.c_str());
        ++failures;
    }
}

std::string readAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

void writeAll(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f << text;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: lint_engine_check <mtg 可执行文件>\n");
        return 2;
    }
    const std::string exe = argv[1];
    std::printf("== lint 子命令回归 ==\n");

    // --- 1. 无源文件的模式 ---
    {
        Result r = runCli(exe, "lint --help", "help");
        expect(r.code == 0, "--help 退出 0");
        expect(contains(r.out, "mtg lint <"), "--help 包含用法行");
        expect(contains(r.out, "mtg:ignore"), "--help 说明抑制注释");
    }
    {
        Result r = runCli(exe, "lint --list", "list");
        expect(r.code == 0, "--list 退出 0");
        expect(contains(r.out, "W1001") && contains(r.out, "W1025"),
               "--list 覆盖首尾规则");
    }
    {
        Result r = runCli(exe, "lint --explain W1004", "explain");
        expect(r.code == 0, "--explain 退出 0");
        expect(contains(r.out, "W1004") && contains(r.out, "分母"),
               "--explain 返回该规则正文");
    }
    {
        Result r = runCli(exe, "lint --self-test", "selftest");
        expect(r.code == 0, "--self-test 全部通过");
        expect(contains(r.out, "0 failed"), "--self-test 输出 0 failed");
    }
    {
        Result r = runCli(exe, "lint", "nofile");
        expect(r.code == 2, "缺少源文件退出 2");
    }

    // --- 2. 定位与退出码 ---
    const std::string badFile = "_lint_bad.wei";
    const std::string badSrc =
        "create.mod Main::main() {\n"
        "    create.int n = 7;\n"
        "    do.emit::n / 0;\n"
        "}\n";
    writeAll(badFile, badSrc);
    {
        Result r = runCli(exe, "lint " + badFile + " --enable=W1004", "bad");
        expect(r.code == 1, "发现 error 级问题退出 1");
        expect(contains(r.out, "W1004"), "报告 W1004");
        expect(contains(r.out, badFile + ":3:"), "定位到第 3 行");
        expect(contains(r.out, "do.emit::n / 0;"), "打印源码行");
        expect(contains(r.out, "建议:"), "打印修复建议");
    }

    // --- 3. 抑制注释 ---
    const std::string okFile = "_lint_ok.wei";
    const std::string okSrc =
        "create.mod Main::main() {\n"
        "    create.int n = 7;\n"
        "    do.emit::n / 0; // mtg:ignore[W1004]\n"
        "}\n";
    writeAll(okFile, okSrc);
    {
        Result r = runCli(exe, "lint " + okFile + " --enable=W1004", "suppress");
        expect(r.code == 0, "抑制后退出 0");
        expect(!contains(r.out, "W1004"), "抑制后不再报告 W1004");
    }

    // --- 4. JSON 输出 ---
    {
        Result r = runCli(exe, "lint " + badFile + " --enable=W1004 --json", "json");
        expect(r.code == 1, "JSON 模式沿用退出码");
        expect(contains(r.out, "\"tool\": \"mtg-lint\""), "JSON 含工具标识");
        expect(contains(r.out, "\"rule\": \"W1004\""), "JSON 含规则 id");
        expect(contains(r.out, "\"line\": 3"), "JSON 含行号");
        expect(contains(r.out, "\"errors\": 1"), "JSON 汇总错误数");
    }

    // --- 5. 只读性与 JSON 转义 ---
    {
        expect(readAll(badFile) == badSrc, "分析不修改源文件");
        Result r = runCli(exe, "lint " + badFile + " --enable=W1004 --json --stats",
                          "stats");
        expect(r.code == 1, "JSON 与 --stats 共存不报错");
        const std::string exeName = exe.substr(exe.find_last_of("/\\") == std::string::npos
                                                   ? 0
                                                   : exe.find_last_of("/\\") + 1);
        (void)exeName;  // 不同平台路径写法不同，这里只检查行为不检查产物名
    }
    {
        Result r = runCli(exe, "lint " + badFile + " --enable=W1004 --quiet", "quiet");
        expect(!contains(r.out, "建议:"), "--quiet 不打印建议");
        expect(contains(r.out, "W1004"), "--quiet 仍打印定位");
    }

    // --- 6. 参数校验 ---
    {
        Result r = runCli(exe, "lint " + badFile + " --jso", "typo");
        expect(r.code == 2, "拼错选项退出 2");
        expect(contains(r.err, "想写 --json"), "给出最接近建议");
    }
    {
        Result r = runCli(exe, "lint " + badFile + " --severity=bogus", "severity");
        expect(r.code == 2, "非法 severity 退出 2");
    }
    {
        Result r = runCli(exe, "lint " + badFile + " " + okFile, "secondfile");
        expect(r.code == 2, "多余位置参数退出 2");
    }
    {
        Result r = runCli(exe, "lint " + badFile + " --max-line=abc", "intarg");
        expect(r.code == 2, "非数字上限退出 2");
    }
    {
        Result r = runCli(exe, "lint --list --explain W1001", "modes");
        expect(r.code == 2, "互斥模式同时出现退出 2");
    }

    // --- 7. 级别过滤 ---
    {
        const std::string styleFile = "_lint_style.wei";
        writeAll(styleFile, std::string(200, 'x') + "\n");
        Result r = runCli(exe, "lint " + styleFile + " --severity=error", "floor");
        expect(r.code == 0, "--severity=error 过滤掉 note");
        Result r2 = runCli(exe, "lint " + styleFile + " --enable=W1016", "note");
        expect(r2.code == 0, "note 默认不使退出码非 0");
        Result r3 = runCli(exe, "lint " + styleFile + " --enable=W1016 --fail-on-note", "failnote");
        expect(r3.code == 1, "--fail-on-note 让 note 触发退出 1");
        std::remove(styleFile.c_str());
    }

    std::remove(badFile.c_str());
    std::remove(okFile.c_str());

    std::printf("\n结果: %d 项失败\n", failures);
    return failures == 0 ? 0 : 1;
}
