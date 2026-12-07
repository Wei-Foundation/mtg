// SPDX-License-Identifier: GPL-3.0-only
// MTG tokens 子命令回归测试（纯 C++，无第三方依赖）。
//
// tokens 只做 read → norm → lex 三阶段，测试锁住四条可判定性质：
//   1. token 流带类型名、文本、行列，且以 Eof 收尾；
//   2. --json 输出结构完整（含 ok/count/tokens/error），括号配平；
//   3. --stat 只输出类型计数；-std 方言先规范化再词法，emit-norm 落盘；
//   4. 词法错误退出 1、命令行错误退出 2；默认只读，绝不写产物。
//
// 用法：tokens_command_check <mtg 可执行文件路径>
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

// 与 cli_options_check.cpp / check_command_check.cpp 同一约定：
// 路径不带空格，命令不加外层引号（MinGW 经 cmd.exe /c 会剥离首尾引号）。
Result runCli(const std::string& exe, const std::string& args, const std::string& tag) {
    const std::string outPath = "_tok_" + tag + ".out";
    const std::string errPath = "_tok_" + tag + ".err";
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
        std::printf("tokens 子命令回归: %d/%d 通过\n", passed_, total_);
        return passed_ == total_ ? 0 : 1;
    }

private:
    int passed_ = 0;
    int total_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: tokens_command_check <mtg 可执行文件路径>\n");
        return 1;
    }
    const std::string exe = argv[1];
    Checks ck;

    const std::string src =
        "create.mod Main::main() {\n"
        "    do.emit::\"Hi\";\n"
        "}\n";
    writeFile("_tok_in.wei", src);

    // 1. 文本模式：类型名 / 文本 / 行列 / Eof 收尾。
    Result plain = runCli(exe, "tokens _tok_in.wei", "plain");
    ck.expectCode(plain, 0, "文本模式");
    ck.expect(contains(plain.out, "[词法分析]"), "应输出词法分析表头");
    ck.expect(contains(plain.out, "Line:Col") && contains(plain.out, "Type") &&
              contains(plain.out, "Text"), "应输出列标题");
    ck.expect(contains(plain.out, "Kw_create"), "create 应识别为 Kw_create");
    ck.expect(contains(plain.out, "Kw_mod"), "mod 应识别为 Kw_mod");
    ck.expect(contains(plain.out, "Ident"), "应包含 Ident 类型");
    ck.expect(contains(plain.out, "StrLit"), "\"Hi\" 应为 StrLit");
    ck.expect(contains(plain.out, "Eof"), "应以 Eof 收尾");
    ck.expect(contains(plain.out, "1:1"), "首 token 应在 1:1");
    ck.expect(readFile("_tok_in.wei") == src, "tokens 不应修改源文件");

    // 2. --json：结构与字段完整，括号配平，无 ANSI 颜色序列。
    Result json = runCli(exe, "tokens _tok_in.wei --json", "json");
    ck.expectCode(json, 0, "--json");
    ck.expect(looksLikeJson(json.out), "JSON 应括号配平且引号闭合");
    ck.expect(contains(json.out, "\"ok\":true"), "JSON 应报告 ok:true");
    ck.expect(contains(json.out, "\"phase\":\"lex\""), "JSON 阶段应为 lex");
    ck.expect(contains(json.out, "\"count\":"), "JSON 应包含 count");
    ck.expect(contains(json.out, "\"type\":\"Kw_create\""), "JSON 应含类型名");
    ck.expect(contains(json.out, "\"text\":\"Hi\""), "JSON 应含字面文本");
    ck.expect(contains(json.out, "\"line\":1"), "JSON 应含行号");
    ck.expect(contains(json.out, "\"col\":1"), "JSON 应含列号");
    ck.expect(contains(json.out, "\"type\":\"Eof\""), "JSON 应以 Eof 收尾");
    ck.expect(contains(json.out, "\"error\":null"), "成功时 error 应为 null");
    ck.expect(!contains(json.out, "\x1b["), "JSON 不应含 ANSI 序列");

    // 3. --stat：只输出统计，不输出逐 token 明细。
    Result stat = runCli(exe, "tokens _tok_in.wei --stat", "stat");
    ck.expectCode(stat, 0, "--stat");
    ck.expect(contains(stat.out, "[词法统计]"), "应输出统计表头");
    ck.expect(contains(stat.out, "种类型"), "应输出类型种数");
    ck.expect(contains(stat.out, "Kw_create"), "统计应含 Kw_create");
    ck.expect(!contains(stat.out, "Line:Col"), "--stat 不应输出逐 token 明细");

    // 4. 方言：先规范化再词法；emit-norm 落盘为 wei27 源码。
    const std::string zh =
        "创建.模块 Main::main() {\n"
        "    输出 \"你好\";\n"
        "}\n";
    writeFile("_tok_zh.wei", zh);
    Result zhRun = runCli(exe, "tokens _tok_zh.wei -std:中文 -emit-norm:_tok_norm.wei --json", "zh");
    ck.expectCode(zhRun, 0, "中文字方言");
    ck.expect(contains(zhRun.out, "\"type\":\"Kw_create\""), "规范化后应为 Kw_create");
    ck.expect(contains(readFile("_tok_norm.wei"), "create.mod"),
              "emit-norm 应导出 wei27 源码");

    // 5. 词法错误：未闭合字符串 → 退出 1；JSON 模式给出结构化 error。
    writeFile("_tok_bad.wei", "create.mod Main::main() {\n    do.emit::\"oops\n}\n");
    Result bad = runCli(exe, "tokens _tok_bad.wei", "bad");
    ck.expectCode(bad, 1, "词法错误文本模式");
    ck.expect(contains(bad.err, "E0100") || contains(bad.err, "unterminated"),
              "应报告词法错误");
    Result badJson = runCli(exe, "tokens _tok_bad.wei --json", "bad_json");
    ck.expectCode(badJson, 1, "词法错误 JSON 模式");
    ck.expect(looksLikeJson(badJson.out), "错误 JSON 也应配平");
    ck.expect(contains(badJson.out, "\"ok\":false"), "错误 JSON 应报告 ok:false");
    ck.expect(contains(badJson.out, "\"error\":{") &&
              contains(badJson.out, "\"code\":"), "错误 JSON 应含 error.code");

    // 6. 参数错误统一退出 2，并给出拼写建议。
    Result unknown = runCli(exe, "tokens _tok_in.wei --jsn", "unknown");
    ck.expectCode(unknown, 2, "未知选项");
    ck.expect(contains(unknown.err, "未知选项"), "未知选项应明确报错");
    ck.expect(contains(unknown.err, "--json"), "未知选项应给出最接近建议");
    Result conflict = runCli(exe, "tokens _tok_in.wei --json --stat", "conflict");
    ck.expectCode(conflict, 2, "--json 与 --stat 冲突");
    Result badStd = runCli(exe, "tokens _tok_in.wei -std:bogus", "bad_std");
    ck.expectCode(badStd, 2, "非法方言");
    Result misplaced = runCli(exe, "tokens --json _tok_in.wei", "misplaced");
    ck.expectCode(misplaced, 2, "源文件位置错误");
    Result missingFile = runCli(exe, "tokens _tok_nope.wei", "missing");
    ck.expectCode(missingFile, 2, "源文件不存在");

    // 7. --help 与 --json+--verbose 组合。
    Result help = runCli(exe, "tokens --help", "help");
    ck.expectCode(help, 0, "tokens --help");
    ck.expect(contains(help.out, "mtg tokens"), "帮助应包含 tokens 用法");
    Result verbose = runCli(exe, "tokens _tok_in.wei --json --verbose", "verbose");
    ck.expectCode(verbose, 0, "--json 与 --verbose 组合");
    ck.expect(looksLikeJson(verbose.out), "组合模式仍应输出合法 JSON");

    // 清理本测试产生的临时文件。
    const char* temps[] = {
        "_tok_in.wei", "_tok_zh.wei", "_tok_bad.wei", "_tok_norm.wei",
        "_tok_plain.out", "_tok_plain.err", "_tok_json.out", "_tok_json.err",
        "_tok_stat.out", "_tok_stat.err", "_tok_zh.out", "_tok_zh.err",
        "_tok_bad.out", "_tok_bad.err", "_tok_bad_json.out", "_tok_bad_json.err",
        "_tok_unknown.out", "_tok_unknown.err", "_tok_conflict.out", "_tok_conflict.err",
        "_tok_bad_std.out", "_tok_bad_std.err", "_tok_misplaced.out", "_tok_misplaced.err",
        "_tok_missing.out", "_tok_missing.err", "_tok_help.out", "_tok_help.err",
        "_tok_verbose.out", "_tok_verbose.err"
    };
    for (const char* p : temps) std::remove(p);

    return ck.report();
}
