// SPDX-License-Identifier: GPL-3.0-only
// MTG 错误码手册完整性回归测试（纯 C++，无第三方依赖）。
//
// 背景：编译器会发射 E0000 / E0004 / E0502 / E0503，但旧手册只收录 14 条，
// `mtg explain` 对这些码误报"未知错误码"，与手册"每个 code 都能查到"的
// 承诺相矛盾。根因是发射点与手册分散维护、缺少一致性校验。
//
// 本测试锁住四条可判定性质：
//   1. 新补录的 4 个码 explain 成功（含中文标题、成因、错误示例、修复）；
//   2. explain 对大小写不敏感（e0004 与 E0004 等价）；
//   3. `--list-codes --check` 返回 0，且自检输出无"缺失/孤立"；
//   4. 未知码仍返回 2，错误行为未被放宽。
//
// 用法：error_codes_check <mtg 可执行文件路径>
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

// 与 cli_options_check.cpp / tokens_command_check.cpp 同一约定：
// 路径不带空格，命令不加外层引号（MinGW 经 cmd.exe /c 会剥离首尾引号）。
Result runCli(const std::string& exe, const std::string& args, const std::string& tag) {
    const std::string outPath = "_ec_" + tag + ".out";
    const std::string errPath = "_ec_" + tag + ".err";
    const std::string cmd = exe + " " + args + " > " + outPath + " 2> " + errPath;
    const int raw = std::system(cmd.c_str());
#if defined(_WIN32)
    int code = raw;
#else
    int code = (raw == -1) ? -1 : WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;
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
    return r;
}

int failures = 0;

void check(bool ok, const std::string& what) {
    if (ok) {
        std::printf("[PASS] %s\n", what.c_str());
    } else {
        std::printf("[FAIL] %s\n", what.c_str());
        ++failures;
    }
}

bool contains(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: error_codes_check <mtg 可执行文件路径>\n");
        return 1;
    }
    const std::string exe = argv[1];

    // 性质 1：4 个补录码都能 explain，且四个栏位齐全。
    const char* added[] = {"E0000", "E0004", "E0502", "E0503"};
    for (const char* code : added) {
        const Result r = runCli(exe, std::string("explain ") + code, code);
        check(r.code == 0, std::string(code) + " explain 退出 0");
        check(contains(r.out, std::string("error[") + code + "]"),
              std::string(code) + " 输出规范标题");
        check(contains(r.out, "成因") && contains(r.out, "错误示例") && contains(r.out, "修复"),
              std::string(code) + " 含成因/示例/修复三栏");
        check(!contains(r.out, "未知错误码"), std::string(code) + " 不再误报未知码");
    }

    // 性质 2：findCode 的大小写容错对补录码同样生效。
    {
        const Result r = runCli(exe, "explain e0004", "lower");
        check(r.code == 0 && contains(r.out, "error[E0004]"),
              "小写 e0004 等价于 E0004");
    }

    // 性质 3：发射码与手册一致性自检通过，且输出无缺口字样。
    {
        const Result r = runCli(exe, "--list-codes --check", "audit");
        check(r.code == 0, "--list-codes --check 退出 0");
        check(contains(r.out, "自检"), "自检输出含统计行");
        check(!contains(r.out, "缺失") && !contains(r.err, "缺失手册条目"),
              "自检未发现缺失条目");
        check(!contains(r.out, "孤立") && !contains(r.err, "孤立手册条目"),
              "自检未发现孤立条目");
    }

    // 性质 4：未知码仍返回 2，错误行为未放宽。
    {
        const Result r = runCli(exe, "explain E9999", "unknown");
        check(r.code == 2, "未知错误码 E9999 退出 2");
        check(contains(r.err, "未知错误码"), "未知码仍给出明确提示");
    }

    // 清理由 runCli 产生的临时输出文件，不在仓库留下垃圾。
    for (const char* code : added) {
        std::remove((std::string("_ec_") + code + ".out").c_str());
        std::remove((std::string("_ec_") + code + ".err").c_str());
    }
    const char* extra[] = {"lower", "audit", "unknown"};
    for (const char* tag : extra) {
        std::remove((std::string("_ec_") + tag + ".out").c_str());
        std::remove((std::string("_ec_") + tag + ".err").c_str());
    }

    std::printf("\n错误码手册回归: %d 项失败\n", failures);
    return failures ? 1 : 0;
}
