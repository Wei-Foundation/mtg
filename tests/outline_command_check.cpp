// SPDX-License-Identifier: GPL-3.0-only
// MTG outline 子命令回归测试（纯 C++，无第三方依赖）。
//
// outline 只做 read → norm → lex → parse 四阶段，取 AST 的声明层信息。
// 本测试锁住六条可判定性质：
//   1. 文本大纲列出模块与函数，并带行:列；
//   2. --json 输出 ok/file/phase/counts/scopes/error，结构配平；
//   3. 函数签名含参数类型与返回类型，export 标记不丢；
//   4. 语法错误退出 1 且 JSON 的 error 带 code/message；
//   5. 参数错误退出 2，拼写错误给出建议；--help 与缺文件不误判；
//   6. 只读：不生成可执行文件，不改变源文件。
//
// 用法：outline_command_check <mtg 可执行文件路径>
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

// 与 tokens_command_check.cpp 同一约定：路径不带空格，
// 命令不加外层引号（MinGW 经 cmd.exe /c 会剥离首尾引号）。
Result runCli(const std::string& exe, const std::string& args, const std::string& tag) {
    const std::string outPath = "_ol_" + tag + ".out";
    const std::string errPath = "_ol_" + tag + ".err";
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

bool fileExists(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return f.good();
}

bool contains(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

// 不引入 JSON 库：只校验引号转义与花括号/方括号配平，足以抓住拼接错误。
bool looksLikeJson(const std::string& s) {
    int braces = 0, brackets = 0;
    bool inStr = false, esc = false;
    for (char c : s) {
        if (inStr) {
            if (esc) esc = false;
            else if (c == '\\') esc = true;
            else if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') inStr = true;
        else if (c == '{') ++braces;
        else if (c == '}') --braces;
        else if (c == '[') ++brackets;
        else if (c == ']') --brackets;
    }
    return !inStr && braces == 0 && brackets == 0;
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
        std::printf("outline 子命令回归: %d/%d 通过\n", passed_, total_);
        return passed_ == total_ ? 0 : 1;
    }

private:
    int passed_ = 0;
    int total_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: outline_command_check <mtg 可执行文件路径>\n");
        return 1;
    }
    const std::string exe = argv[1];
    Checks ck;

    const std::string src =
        "export create.mod Math::add(int a, int b).int {\n"
        "    return a + b;\n"
        "}\n"
        "create.mod Main::main() {\n"
        "    do.emit::Math::add(1, 2);\n"
        "}\n";
    const std::string file = "_ol_in.wei";
    writeFile(file, src);
    const std::string before = readFile(file);

    // ── 文本模式：模块/函数/签名/位置 ────────────────────────────────
    Result text = runCli(exe, "outline " + file, "text");
    ck.expectCode(text, 0, "文本大纲");
    ck.expect(contains(text.out, "[符号大纲]"), "文本模式应打印大纲头");
    ck.expect(contains(text.out, "module Main"), "应列出 Main 模块");
    ck.expect(contains(text.out, "module Math"), "应列出 Math 模块");
    ck.expect(contains(text.out, "function main"), "应列出 main 函数");
    ck.expect(contains(text.out, "add(int a, int b) -> int"), "应给出完整函数签名");
    ck.expect(contains(text.out, "[export]"), "应保留 export 标记");
    ck.expect(contains(text.out, "L1:C1"), "应带行列位置");

    // ── JSON 模式：结构、计数、错误字段 ──────────────────────────────
    Result json = runCli(exe, "outline " + file + " --json", "json");
    ck.expectCode(json, 0, "JSON 大纲");
    ck.expect(looksLikeJson(json.out), "JSON 应花括号/方括号配平");
    ck.expect(contains(json.out, "\"ok\":true"), "成功时 ok 应为 true");
    ck.expect(contains(json.out, "\"phase\":\"parse\""), "成功阶段应为 parse");
    ck.expect(contains(json.out, "\"modules\":2"), "模块计数应为 2");
    ck.expect(contains(json.out, "\"functions\":2"), "函数计数应为 2");
    ck.expect(contains(json.out, "\"error\":null"), "成功时 error 应为 null");
    ck.expect(contains(json.out, "\"flags\":\"export\""), "JSON 应含 export 标记");
    ck.expect(contains(json.out, "\"detail\":\"add(int a, int b) -> int\""),
              "JSON 应含函数签名字符串");

    // 方言别名与显式 wei27 应等价。
    Result stdRun = runCli(exe, "outline " + file + " --json -std:wei27", "std");
    ck.expectCode(stdRun, 0, "显式方言");
    ck.expect(stdRun.out == json.out, "显式 wei27 的输出应与默认一致");

    // ── 语法错误：退出 1，JSON 错误对象带 code/message ───────────────
    const std::string badFile = "_ol_bad.wei";
    writeFile(badFile, "create.mod Main::main() { if ( { }\n");
    Result bad = runCli(exe, "outline " + badFile + " --json", "bad");
    ck.expectCode(bad, 1, "语法错误");
    ck.expect(contains(bad.out, "\"ok\":false"), "失败时 ok 应为 false");
    ck.expect(contains(bad.out, "\"code\":"), "错误对象应带 code");
    ck.expect(contains(bad.out, "\"message\":"), "错误对象应带 message");

    // ── 参数错误与帮助 ───────────────────────────────────────────────
    Result typo = runCli(exe, "outline " + file + " --jso", "typo");
    ck.expectCode(typo, 2, "拼错选项");
    ck.expect(contains(typo.err, "--json"), "拼错 --json 应给出建议");

    Result missing = runCli(exe, "outline", "missing");
    ck.expectCode(missing, 2, "缺少源文件");

    Result help = runCli(exe, "outline --help", "help");
    ck.expectCode(help, 0, "子命令帮助");
    ck.expect(contains(help.out, "mtg outline"), "帮助应列出 outline 用法");

    Result badStd = runCli(exe, "outline " + file + " -std:xyz", "badstd");
    ck.expectCode(badStd, 2, "未知方言");

    // ── 只读性：源文件不变，不生成同名可执行文件 ─────────────────────
    ck.expect(readFile(file) == before, "outline 不应修改源文件");
    ck.expect(!fileExists("_ol_in.exe"), "outline 不应生成可执行文件");

    return ck.report();
}
