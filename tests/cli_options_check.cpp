// SPDX-License-Identifier: GPL-3.0-only
// MTG CLI 选项校验回归测试（纯 C++，无第三方依赖）。
//
// 背景：旧版 build 循环只逐一识别已知选项，其它参数一律静默忽略。
// 拼错的 "-oopt"、误加的第二个源文件、-o 后忘写路径等问题都不会报错，
// 用户直到运行产物时才发现开关没生效。本测试锁住修复后的行为。
//
// 用法：cli_options_check <mtg 可执行文件路径>
// 退出码：全部通过 0，任一失败 1。

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <direct.h>
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {

struct Result {
    int code = -1;
    std::string out;
    std::string err;
};

std::string quote(const std::string& s) {
    return "\"" + s + "\"";
}

// 测试命令里的可执行文件名与临时文件名都是无空格的简单名字。
// cmd.exe /c 对以引号开头的整条命令有剥离首尾引号的怪癖，这里不加引号，
// 避免 "mtg.exe" 的首引号被吃掉后拼成非法命令。
std::string shellQuote(const std::string& s) {
    return s;
}

Result runCli(const std::string& exe, const std::string& args,
              const std::string& /*workDir*/, const std::string& tag) {
    // 全部使用相对于当前工作目录的文件名：Windows 命令解释器对带引号的
    // 绝对路径（尤其含盘符和反斜杠）解析不稳定，相对路径可避免误报。
    const std::string outPath = "_cli_" + tag + ".out";
    const std::string errPath = "_cli_" + tag + ".err";
    std::string cmd = shellQuote(exe) + " " + args + " > " +
                      shellQuote(outPath) + " 2> " + shellQuote(errPath);
    int raw = std::system(cmd.c_str());
#if defined(_WIN32)
    int code = raw;
#else
    int code = (raw == -1) ? -1 : WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;
#endif
    Result r;
    r.code = code;
    {
        std::ifstream f(outPath, std::ios::binary);
        std::ostringstream ss;
        ss << f.rdbuf();
        r.out = ss.str();
    }
    {
        std::ifstream f(errPath, std::ios::binary);
        std::ostringstream ss;
        ss << f.rdbuf();
        r.err = ss.str();
    }
    return r;
}

std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

bool contains(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

class Checks {
public:
    explicit Checks(std::string name) : name_(std::move(name)) {}

    void expect(bool cond, const std::string& what) {
        ++total_;
        if (cond) {
            ++passed_;
        } else {
            std::fprintf(stderr, "  [FAIL] %s :: %s\n", name_.c_str(), what.c_str());
        }
    }

    void expectCode(const Result& r, int code, const std::string& label) {
        expect(r.code == code,
               label + " (期望退出码 " + std::to_string(code) +
               "，实际 " + std::to_string(r.code) + ")");
    }

    void expectText(const Result& r, bool useErr, const std::string& needle) {
        const std::string& text = useErr ? r.err : r.out;
        expect(contains(text, needle),
               std::string("输出缺少 '") + needle + "'");
    }

    bool ok() const { return passed_ == total_; }
    int passed() const { return passed_; }
    int total() const { return total_; }

private:
    std::string name_;
    int total_ = 0;
    int passed_ = 0;
};

// 最小可编译程序：build 与 precompile 两条路径都能解析，避免把源码错误
// 误判成参数校验失败。
const char* kSample = "create.mod Main::main() {\n"
                      "    do.emit::42;\n"
                      "}\n";

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: cli_options_check <mtg 可执行文件>\n");
        return 1;
    }
    const std::string exe = argv[1];

    char buf[4096];
    if (!::getcwd(buf, sizeof(buf))) {
        std::fprintf(stderr, "无法取得当前目录\n");
        return 1;
    }
    const std::string work = std::string(buf);
    const std::string src = "_cli_probe.wei";
    {
        std::ofstream f(src, std::ios::binary | std::ios::trunc);
        f << kSample;
    }
    if (slurp(src).empty()) {
        std::fprintf(stderr, "无法写入测试源文件 %s\n", src.c_str());
        return 1;
    }

    Checks checks("cli-options");
    const std::string S = quote(src);

    // 1) 基线：合法参数组合必须照常编译成功。
    Result ok = runCli(exe, "build " + S + " -o _cli_ok.exe", work, "ok");
    checks.expectCode(ok, 0, "合法 build");

    // 2) 拼错的 -oopt 曾被静默忽略；现在应报错并建议 -o。
    Result typo = runCli(exe, "build " + S + " -oopt -o _cli_typo.exe", work, "typo");
    checks.expectCode(typo, 2, "-oopt");
    checks.expectText(typo, true, "未知选项");
    checks.expectText(typo, true, "-oopt");
    checks.expectText(typo, true, "你是否想写");

    // 3) 长选项拼错也应给出建议。
    Result targetTypo = runCli(exe, "build " + S + " -targt win64", work, "targt");
    checks.expectCode(targetTypo, 2, "-targt");
    checks.expectText(targetTypo, true, "-target");

    // 4) 完全无关的选项不硬凑建议。
    Result junk = runCli(exe, "build " + S + " -zzzzzzzzzz", work, "junk");
    checks.expectCode(junk, 2, "-zzzzzzzzzz");
    checks.expectText(junk, true, "未知选项");

    // 5) 第二个源文件不能悄悄丢掉。
    Result extra = runCli(exe, "build " + S + " extra.wei", work, "extra");
    checks.expectCode(extra, 2, "多余位置参数");
    checks.expectText(extra, true, "多余的位置参数");

    // 6) 独立取值选项不能吞掉下一个选项。
    Result oMissing = runCli(exe, "build " + S + " -o -g", work, "omissing");
    checks.expectCode(oMissing, 2, "-o -g");
    checks.expectText(oMissing, true, "-o 缺少输出文件路径");

    Result targetMissing = runCli(exe, "build " + S + " -target -no-opt", work, "tmissing");
    checks.expectCode(targetMissing, 2, "-target -no-opt");
    checks.expectText(targetMissing, true, "-target 缺少目标平台");

    // 7) 前缀式选项缺值。
    Result normMissing = runCli(exe, "build " + S + " -emit-norm:", work, "norm");
    checks.expectCode(normMissing, 2, "-emit-norm:");
    checks.expectText(normMissing, true, "-emit-norm: 缺少输出文件路径");

    // 8) 检测等级错误统一走退出码 2，并列出可选值。
    Result checkBad = runCli(exe, "build " + S + " -check=bogus", work, "checkbad");
    checks.expectCode(checkBad, 2, "-check=bogus");
    checks.expectText(checkBad, true, "未知的 -check 等级");
    checks.expectText(checkBad, true, "none / min / standard / full");

    // 9) 源文件之后的 --help 打印帮助并退出 0。
    Result help = runCli(exe, "build " + S + " --help", work, "help");
    checks.expectCode(help, 0, "build --help");
    checks.expectText(help, false, "用法:");

    // 10) 全局颜色开关在 build 里仍被接受。
    Result noColor = runCli(exe, "build " + S + " -no-color -o _cli_nc.exe", work, "nocolor");
    checks.expectCode(noColor, 0, "-no-color");
    Result color = runCli(exe, "build " + S + " -color -o _cli_c.exe", work, "color");
    checks.expectCode(color, 0, "-color");

    // 11) 目标平台拼写错误仍由平台校验兜底。
    Result badTarget = runCli(exe, "build " + S + " -target win32", work, "win32");
    checks.expectCode(badTarget, 2, "-target win32");
    checks.expectText(badTarget, true, "未知的目标平台");

    // 12) precompile 的 -o 同样检查缺值与未知参数。
    Result preMissing = runCli(exe, "precompile " + S + " -o", work, "premissing");
    checks.expectCode(preMissing, 2, "precompile -o");
    checks.expectText(preMissing, true, "-o 缺少输出文件路径");
    Result preJunk = runCli(exe, "precompile " + S + " -opt", work, "prejunk");
    checks.expectCode(preJunk, 2, "precompile -opt");
    checks.expectText(preJunk, true, "未知选项");
    Result preOk = runCli(exe, "precompile " + S + " -o _cli_probe.mod", work, "preok");
    checks.expectCode(preOk, 0, "precompile 合法");

    // 13) 全选项组合（含前缀式）不得被白名单误伤。
    Result combo = runCli(exe, "build " + S +
                          " -o _cli_combo.exe -target win64 -std:wei27 -check=min"
                          " -no-opt -g -no-error-trace -verbose", work, "combo");
    checks.expectCode(combo, 0, "全选项组合");

    // 清理探针文件，避免污染工作区。
    ::remove(src.c_str());
    ::remove("_cli_probe.mod");
    ::remove("_cli_ok.exe");
    ::remove("_cli_nc.exe");
    ::remove("_cli_c.exe");
    ::remove("_cli_combo.exe");
    for (const char* tag : {"ok", "typo", "targt", "junk", "extra", "omissing",
                            "tmissing", "norm", "checkbad", "help", "nocolor",
                            "color", "win32", "premissing", "prejunk", "preok",
                            "combo"}) {
        const std::string base = "_cli_" + std::string(tag);
        ::remove((base + ".out").c_str());
        ::remove((base + ".err").c_str());
    }

    std::printf("CLI 选项校验: %d/%d 通过\n", checks.passed(), checks.total());
    return checks.ok() ? 0 : 1;
}
