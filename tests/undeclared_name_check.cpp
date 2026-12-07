// SPDX-License-Identifier: GPL-3.0-only
// MTG 类型检查阶段"未声明名字"富诊断回归测试（纯 C++，无第三方依赖）。
//
// 以前 Ident / IndexExpr / AssignStmt 三个出口抛裸 runtime_error，只有
// CallExpr 有 E0425 富诊断；同一类手误在 IDE 里出现两种形态。本测试锁住：
//   1. 四条出口（标识符 / 下标 / 赋值 / 函数调用）一律 E0425；
//   2. 拼写接近时给出 "你是否想写" 建议，并标明候选来自哪一层符号表；
//   3. 没有相近候选时给出可操作的 note，而不是只说"未声明"；
//   4. 富诊断带源码行、^ 标注，JSON 模式可解析且无 ANSI 序列；
//   5. 合法源码仍然通过；check 只读，不产出可执行文件。
//
// 用法：undeclared_name_check <mtg 可执行文件路径>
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

// 与仓库里其它 CLI 测试同一约定：路径不带空格，
// 命令不加外层引号（MinGW 经 cmd.exe /c 会剥离首尾引号）。
Result runCli(const std::string& exe, const std::string& args, const std::string& tag) {
    const std::string outPath = "_und_" + tag + ".out";
    const std::string errPath = "_und_" + tag + ".err";
    const std::string cmd = exe + " check " + args + " > " + outPath + " 2> " + errPath;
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
    return r;
}

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary);
    f << text;
}

bool fileExists(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return f.good();
}

bool contains(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

class Checks {
public:
    void expect(bool cond, const std::string& label) {
        ++total_;
        if (cond) {
            ++passed_;
        } else {
            std::fprintf(stderr, "FAIL: %s\n", label.c_str());
        }
    }
    void expectCode(const Result& r, int code, const std::string& label) {
        expect(r.code == code,
               label + " (期望 " + std::to_string(code) + "，实际 " +
               std::to_string(r.code) + ")");
    }
    void expectErr(const Result& r, const std::string& needle) {
        expect(contains(r.err, needle), "stderr 缺少 '" + needle + "'");
    }
    void expectNoErr(const Result& r, const std::string& needle) {
        expect(!contains(r.err, needle), "stderr 不应含 '" + needle + "'");
    }
    int passed() const { return passed_; }
    int total() const { return total_; }
    bool ok() const { return passed_ == total_; }

private:
    int passed_ = 0;
    int total_ = 0;
};

// 合法基线：count 已声明，do.emit 读取它应通过。
const char* kOk = "create.mod Main::main() {\n"
                  "    create.int count = 1;\n"
                  "    do.emit::count;\n"
                  "}\n";

// 标识符手误：coun / count 只差一个字符。
const char* kIdent = "create.mod Main::main() {\n"
                     "    create.int count = 1;\n"
                     "    do.emit::coun;\n"
                     "}\n";

// 赋值手误：给未声明的 coun 赋值。
const char* kAssign = "create.mod Main::main() {\n"
                      "    create.int count = 1;\n"
                      "    coun = 2;\n"
                      "}\n";

// 下标手误：访问未声明数组 cou[0]。
const char* kIndex = "create.mod Main::main() {\n"
                     "    create.int count = 1;\n"
                     "    do.emit::cou[0];\n"
                     "}\n";

// 函数手误：Math::fuct 对 Math::fact。
const char* kCall = "create.mod Math::fact(int n).int {\n"
                    "    return n;\n"
                    "}\n"
                    "create.mod Main::main() {\n"
                    "    do.emit::Math::fuct(6);\n"
                    "}\n";

// 完全不相近的名字：不应给出误导性建议。
const char* kFar = "create.mod Main::main() {\n"
                   "    create.int count = 1;\n"
                   "    do.emit::zzzzzzzzzzzzzz;\n"
                   "}\n";

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: undeclared_name_check <mtg.exe>\n");
        return 2;
    }
    const std::string exe(argv[1]);
    Checks checks;

    writeFile("_und_ok.wei", kOk);
    writeFile("_und_ident.wei", kIdent);
    writeFile("_und_assign.wei", kAssign);
    writeFile("_und_index.wei", kIndex);
    writeFile("_und_call.wei", kCall);
    writeFile("_und_far.wei", kFar);

    // 1) 合法源码仍是 0；只读，不生成 exe。
    const Result ok = runCli(exe, "_und_ok.wei", "ok");
    checks.expectCode(ok, 0, "合法源码");
    checks.expect(!fileExists("_und_ok.exe"), "check 不应生成可执行文件");

    // 2) 标识符手误：E0425 + 局部变量建议。
    const Result ident = runCli(exe, "_und_ident.wei", "ident");
    checks.expectCode(ident, 1, "标识符手误退出码");
    checks.expectErr(ident, "E0425");
    checks.expectErr(ident, "未声明标识符");
    checks.expectErr(ident, "你是否想写 'count'");
    checks.expectErr(ident, "局部变量");

    // 3) 赋值手误：措辞是"未声明变量"，同一个码。
    const Result assign = runCli(exe, "_und_assign.wei", "assign");
    checks.expectCode(assign, 1, "赋值手误退出码");
    checks.expectErr(assign, "E0425");
    checks.expectErr(assign, "未声明变量");
    checks.expectErr(assign, "你是否想写 'count'");

    // 4) 下标手误：也走统一出口。
    const Result index = runCli(exe, "_und_index.wei", "index");
    checks.expectCode(index, 1, "下标手误退出码");
    checks.expectErr(index, "E0425");
    checks.expectErr(index, "未声明标识符");

    // 5) 函数手误：码不变，候选来自全局符号表。
    const Result call = runCli(exe, "_und_call.wei", "call");
    checks.expectCode(call, 1, "函数手误退出码");
    checks.expectErr(call, "E0425");
    checks.expectErr(call, "未声明函数");
    checks.expectErr(call, "Math::fact");

    // 6) 没有相近候选：给可操作 note，不给误导建议。
    const Result far = runCli(exe, "_und_far.wei", "far");
    checks.expectCode(far, 1, "无候选手误退出码");
    checks.expectErr(far, "E0425");
    checks.expectErr(far, "检查拼写与大小写");
    checks.expectNoErr(far, "你是否想写");

    // 7) 富诊断带源码行与 ^ 标注；JSON 模式可解析、无 ANSI 序列。
    checks.expectErr(ident, "do.emit::coun;");
    checks.expectErr(ident, "^");
    const Result json = runCli(exe, "_und_ident.wei --json", "json");
    checks.expectCode(json, 1, "JSON 模式退出码");
    checks.expect(contains(json.out, "\"code\":\"E0425\""), "JSON 缺少 E0425");
    checks.expect(contains(json.out, "\"phase\":\"types\""), "JSON 阶段应为 types");
    checks.expect(!contains(json.out, "\x1b["), "JSON 含 ANSI 序列");

    std::printf("未声明名字诊断: %d/%d 通过\n", checks.passed(), checks.total());
    return checks.ok() ? 0 : 1;
}
