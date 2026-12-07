// SPDX-License-Identifier: GPL-3.0-only
// MTG check 子命令回归测试（纯 C++，无第三方依赖）。
//
// check 只跑编译器前端，不写代码、不生成可执行文件。这里锁住四件事：
//   1. 合法源码返回 0，错误源码返回 1（与 build 的退出码语义区分：2 是命令行错误）；
//   2. --json 输出结构化诊断，且不含 ANSI 颜色序列；
//   3. check 的选项白名单不接受 build 专属选项（-o / -target）；
//   4. check 全程不落盘可执行文件。
//
// 用法：check_command_check <mtg 可执行文件路径>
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

// 与 cli_options_check.cpp 同样的约定：不使用带空格的路径，也不手工给
// 命令加引号。MinGW 下 std::system 经 cmd.exe /c 执行时会剥离以引号开头
// 的整条命令的首尾引号，加引号反而会把命令拼坏。
Result runCli(const std::string& exe, const std::string& args, const std::string& tag) {
    const std::string outPath = "_chk_" + tag + ".out";
    const std::string errPath = "_chk_" + tag + ".err";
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

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary);
    f << text;
}

bool exists(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return f.good();
}

bool contains(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

class Checks {
public:
    void expect(bool cond, const std::string& what) {
        ++total_;
        if (cond) ++passed_;
        else std::fprintf(stderr, "  [FAIL] %s\n", what.c_str());
    }

    void expectCode(const Result& r, int code, const std::string& label) {
        expect(r.code == code,
               label + " (期望 " + std::to_string(code) + "，实际 " +
               std::to_string(r.code) + ")");
    }

    void expectOut(const Result& r, const std::string& needle) {
        expect(contains(r.out, needle), "stdout 缺少 '" + needle + "'");
    }

    void expectErr(const Result& r, const std::string& needle) {
        expect(contains(r.err, needle), "stderr 缺少 '" + needle + "'");
    }

    int passed() const { return passed_; }
    int total() const { return total_; }
    bool ok() const { return passed_ == total_; }

private:
    int passed_ = 0;
    int total_ = 0;
};

const char* kOk = "create.mod Main::main() {\n"
                  "    do.emit::42;\n"
                  "}\n";

// 中文方言样例：只有走 -std:zh 的方言改写路径才能正确解析。
const char* kZh = "创建.模块 Main::main() {\n"
                  "    创建.整型 n = 3;\n"
                  "    输出 n;\n"
                  "}\n";

const char* kBad = "create.mod Main::main() {\n"
                   "    do.emit::;\n"
                   "}\n";

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: check_command_check <mtg.exe>\n");
        return 2;
    }
    const std::string exe(argv[1]);
    Checks checks;

    const std::string okSrc = "_chk_ok.wei";
    const std::string zhSrc = "_chk_zh.wei";
    const std::string badSrc = "_chk_bad.wei";
    writeFile(okSrc, kOk);
    writeFile(zhSrc, kZh);
    writeFile(badSrc, kBad);
    ::remove("_chk_ok.exe");

    // 1) 合法 wei27 源码：check 通过且不产出可执行文件。
    Result ok = runCli(exe, "check " + okSrc, "ok");
    checks.expectCode(ok, 0, "合法源码 check");
    checks.expectOut(ok, "[检查通过]");
    checks.expect(!exists("_chk_ok.exe"), "check 不应生成 .exe");

    // 2) 中文方言：显式 -std:zh 后与 wei27 走同一条前端流水线。
    Result zh = runCli(exe, "check " + zhSrc + " -std:zh", "zh");
    checks.expectCode(zh, 0, "中文方言 check");
    checks.expectOut(zh, "[检查通过]");

    // 3) 语法错误：退出 1，诊断在 stderr（与命令行错误 2 区分）。
    Result bad = runCli(exe, "check " + badSrc, "bad");
    checks.expectCode(bad, 1, "语法错误 check");
    checks.expect(!contains(bad.out, "[检查通过]"), "错误源码不应报告通过");
    checks.expect(!bad.err.empty(), "语法错误应给出诊断");

    // 4) 合法源码 JSON 输出。
    Result jOk = runCli(exe, "check " + okSrc + " --json", "jok");
    checks.expectCode(jOk, 0, "合法源码 JSON check");
    checks.expectOut(jOk, "\"ok\":true");
    checks.expectOut(jOk, "\"items\":");
    checks.expectOut(jOk, "\"modules\":1");
    checks.expectOut(jOk, "\"error\":null");

    // 5) 错误源码 JSON 输出：错误码、位置、阶段、消息齐全。
    Result jBad = runCli(exe, "check " + badSrc + " --json", "jbad");
    checks.expectCode(jBad, 1, "语法错误 JSON check");
    checks.expectOut(jBad, "\"ok\":false");
    checks.expectOut(jBad, "\"code\":");
    checks.expectOut(jBad, "\"message\":");
    checks.expectOut(jBad, "\"line\":");
    checks.expectOut(jBad, "\"col\":");
    checks.expectOut(jBad, "\"phase\":");

    // 6) JSON 输出必须无 ANSI 序列，供 IDE / CI 直接解析。
    checks.expect(!contains(jOk.out, "\033["), "合法 JSON 不应含 ANSI");
    checks.expect(!contains(jBad.out, "\033["), "错误 JSON 不应含 ANSI");

    // 7) 文件不存在：属于前端 read 阶段失败，退出 1 且阶段字段为 read。
    Result missing = runCli(exe, "check _chk_no_such_file.wei --json", "missing");
    checks.expectCode(missing, 1, "源文件缺失");
    checks.expectOut(missing, "\"phase\":\"read\"");
    checks.expectOut(missing, "\"ok\":false");

    // 8) --json 写在源文件之前属于参数顺序错误，退出 2。
    Result order = runCli(exe, "check --json " + okSrc, "order");
    checks.expectCode(order, 2, "选项写在源文件之前");
    checks.expectErr(order, "缺少源文件参数");

    // 9) 拼错选项给出编辑距离建议。
    Result typo = runCli(exe, "check " + okSrc + " --jsonn", "typo");
    checks.expectCode(typo, 2, "拼错选项");
    checks.expectErr(typo, "--json");

    // 10) build 专属选项不得被 check 悄悄接受。
    Result outOpt = runCli(exe, "check " + okSrc + " -o _chk_should_not_exist.exe", "outopt");
    checks.expectCode(outOpt, 2, "check 拒绝 -o");
    checks.expect(!exists("_chk_should_not_exist.exe"), "check 不应接受 -o 并写文件");

    Result targetOpt = runCli(exe, "check " + okSrc + " -target linux64", "targetopt");
    checks.expectCode(targetOpt, 2, "check 拒绝 -target");

    // 11) 前缀式选项缺值与非法方言。
    Result normMissing = runCli(exe, "check " + okSrc + " -emit-norm:", "normmiss");
    checks.expectCode(normMissing, 2, "-emit-norm: 缺值");

    Result stdBad = runCli(exe, "check " + okSrc + " -std:nope", "stdbad");
    checks.expectCode(stdBad, 2, "非法 -std 值");
    checks.expectErr(stdBad, "未知的 -std 值");

    // 12) 多余位置参数。
    Result extra = runCli(exe, "check " + okSrc + " " + zhSrc, "extra");
    checks.expectCode(extra, 2, "多余位置参数");
    checks.expectErr(extra, "多余的位置参数");

    // 13) mtg check --help 不要求源文件。
    Result help = runCli(exe, "check --help", "help");
    checks.expectCode(help, 0, "check --help");
    checks.expectOut(help, "mtg check <文件>");

    // 14) -emit-norm:<文件> 在 check 路径同样可用（中文 → wei27）。
    const std::string normOut = "_chk_norm.wei";
    ::remove(normOut.c_str());
    Result norm = runCli(exe, "check " + zhSrc + " -std:zh -emit-norm:" + normOut, "norm");
    checks.expectCode(norm, 0, "check 导出规范化源码");
    checks.expect(exists(normOut), "规范化源码应落盘");

    // 清理探针文件。
    for (const char* p : {"_chk_ok.wei", "_chk_zh.wei", "_chk_bad.wei",
                          "_chk_norm.wei", "_chk_norm.out", "_chk_norm.err"}) {
        ::remove(p);
    }
    for (const char* tag : {"ok", "zh", "bad", "jok", "jbad", "missing", "order",
                            "typo", "outopt", "targetopt", "normmiss", "stdbad",
                            "extra", "help"}) {
        const std::string base = "_chk_" + std::string(tag);
        ::remove((base + ".out").c_str());
        ::remove((base + ".err").c_str());
    }

    std::printf("check 子命令回归: %d/%d 通过\n", checks.passed(), checks.total());
    return checks.ok() ? 0 : 1;
}
