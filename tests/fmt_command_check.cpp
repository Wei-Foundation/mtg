// SPDX-License-Identifier: GPL-3.0-only
// MTG fmt 子命令回归测试（纯 C++，无第三方依赖）。
//
// fmt 只调整空白，因此测试锁住的不是「好看」而是四条可判定的性质：
//   1. 运算符/逗号/注释前的空格与花括号缩进符合约定；
//   2. 字符串字面量与注释内容逐字保留（含中文与分号）；
//   3. 幂等：format(format(s)) == format(s)，--check 才能稳定用于 CI；
//   4. 默认不落盘，只有 --write / -o 才写文件；参数错误退出 2。
//
// 用法：fmt_command_check <mtg 可执行文件路径>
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

// 与 cli_options_check.cpp / check_command_check.cpp 保持同一约定：
// 路径不带空格，命令不加外层引号（MinGW 经 cmd.exe /c 会剥离首尾引号）。
Result runCli(const std::string& exe, const std::string& args, const std::string& tag) {
    const std::string outPath = "_fmt_" + tag + ".out";
    const std::string errPath = "_fmt_" + tag + ".err";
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

std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream ss; ss << f.rdbuf();
    return ss.str();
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
        expect(r.code == code, label + " 退出码应为 " + std::to_string(code) +
               "，实际 " + std::to_string(r.code));
    }

    int report() const {
        std::printf("fmt 子命令回归: %d/%d 通过\n", passed_, total_);
        return passed_ == total_ ? 0 : 1;
    }

private:
    int total_ = 0;
    int passed_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: fmt_command_check <mtg 可执行文件>\n");
        return 2;
    }
    const std::string exe = argv[1];
    Checks ck;

    const std::string src =
        "create.mod Main::main() {\n"
        "  do.emit::\"a,b;中文\";//注释,不改\n"
        "  if(1<2){\n"
        "    let x=-1;\n"
        "    do.emit::\"x=\"+x;\n"
        "  }\n"
        "}\n";
    const std::string want =
        "create.mod Main::main() {\n"
        "    do.emit::\"a,b;中文\"; //注释,不改\n"
        "    if (1 < 2) {\n"
        "        let x = -1;\n"
        "        do.emit::\"x=\" + x;\n"
        "    }\n"
        "}\n";

    writeFile("_fmt_in.wei", src);

    // 1. 默认输出：只打印到 stdout，不修改源文件。
    Result plain = runCli(exe, "fmt _fmt_in.wei", "plain");
    ck.expectCode(plain, 0, "默认格式化");
    ck.expect(plain.out == want, "默认输出应为规范格式");
    ck.expect(readFile("_fmt_in.wei") == src, "默认不应修改源文件");
    ck.expect(contains(plain.out, "\"a,b;中文\""), "字符串内容应逐字保留");
    ck.expect(contains(plain.out, "//注释,不改"), "行注释内容应逐字保留");

    // 2. 幂等：把第一次的输出再格式化一次必须完全相同。
    writeFile("_fmt_once.wei", want);
    Result twice = runCli(exe, "fmt _fmt_once.wei", "twice");
    ck.expectCode(twice, 0, "二次格式化");
    ck.expect(twice.out == want, "格式化必须幂等");

    // 3. --check：未格式化返回 1，已格式化返回 0，且都不写文件。
    Result bad = runCli(exe, "fmt _fmt_in.wei --check", "check_bad");
    ck.expectCode(bad, 1, "--check 未格式化");
    ck.expect(contains(bad.err, "需要格式化"), "--check 应报告需要格式化");
    ck.expect(bad.out.empty(), "--check 不应输出格式化后的源码");
    ck.expect(readFile("_fmt_in.wei") == src, "--check 不应修改源文件");

    Result good = runCli(exe, "fmt _fmt_once.wei --check", "check_good");
    ck.expectCode(good, 0, "--check 已格式化");
    ck.expect(contains(good.out, "已是规范格式"), "--check 通过提示");

    // 4. --write 就地写回；-o 写到指定文件且源文件保持不变。
    writeFile("_fmt_write.wei", src);
    Result write = runCli(exe, "fmt _fmt_write.wei --write", "write");
    ck.expectCode(write, 0, "--write");
    ck.expect(readFile("_fmt_write.wei") == want, "--write 应写回规范格式");

    Result out = runCli(exe, "fmt _fmt_in.wei -o _fmt_out.wei", "out");
    ck.expectCode(out, 0, "-o 输出");
    ck.expect(readFile("_fmt_out.wei") == want, "-o 应写入目标文件");
    ck.expect(readFile("_fmt_in.wei") == src, "-o 不应修改源文件");

    // 5. --width 只影响缩进宽度，不影响其余空白规则。
    Result width = runCli(exe, "fmt _fmt_in.wei --width=2", "width");
    ck.expectCode(width, 0, "--width");
    ck.expect(contains(width.out, "\n  do.emit::"), "--width=2 应为两层缩进");

    // 6. 参数错误统一退出 2，并给出拼写建议。
    Result unknown = runCli(exe, "fmt _fmt_in.wei --widt=2", "unknown");
    ck.expectCode(unknown, 2, "未知选项");
    ck.expect(contains(unknown.err, "未知选项"), "未知选项应明确报错");
    ck.expect(contains(unknown.err, "--width="), "未知选项应给出最接近的建议");

    Result conflict = runCli(exe, "fmt _fmt_in.wei --check --write", "conflict");
    ck.expectCode(conflict, 2, "--check 与 --write 冲突");

    Result missing = runCli(exe, "fmt _fmt_nope.wei", "missing");
    ck.expectCode(missing, 2, "源文件不存在");

    Result help = runCli(exe, "fmt --help", "help");
    ck.expectCode(help, 0, "fmt --help");
    ck.expect(contains(help.out, "mtg fmt"), "帮助应包含 fmt 用法");

    // 清理本测试产生的临时文件。
    const char* temps[] = {
        "_fmt_in.wei", "_fmt_once.wei", "_fmt_write.wei", "_fmt_out.wei",
        "_fmt_plain.out", "_fmt_plain.err", "_fmt_twice.out", "_fmt_twice.err",
        "_fmt_check_bad.out", "_fmt_check_bad.err", "_fmt_check_good.out",
        "_fmt_check_good.err", "_fmt_write.out", "_fmt_write.err",
        "_fmt_out.out", "_fmt_out.err", "_fmt_width.out", "_fmt_width.err",
        "_fmt_unknown.out", "_fmt_unknown.err", "_fmt_conflict.out",
        "_fmt_conflict.err", "_fmt_missing.out", "_fmt_missing.err",
        "_fmt_help.out", "_fmt_help.err"
    };
    for (const char* p : temps) std::remove(p);

    return ck.report();
}
