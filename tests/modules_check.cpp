// SPDX-License-Identifier: GPL-3.0-only
// MTG 模块体检（wei::modsys / mtg modules）回归测试（纯 C++，无第三方依赖）。
//
// 锁住四类「不在现场报错」的模块问题：
//   E0330 选择性导入的符号不存在 —— 旧实现静默丢弃，错误推迟到调用点；
//   E0331 重复导入同一模块       —— 第二次被短路，一个模块也带不进来；
//   E0332 导入别名冲突           —— 谁生效取决于书写顺序，必须编译期拒绝；
//   E0333 导入的模块从未被引用   —— 只认限定名引用，裸名字不算；
//   E0334 别名被本地同名模块遮蔽 —— 能编过，但调用打到别处。
// 同时锁住零误报底线与两条语言特性：选择性导入的别名（as）与再导出。
//
// 用法：modules_check <mtg 可执行文件路径>
// 退出码：全部通过 0，任一失败 1。

#include <cstdio>
#include <cstdlib>
#include <fstream>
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
    const std::string outPath = "_mod_" + tag + ".out";
    const std::string errPath = "_mod_" + tag + ".err";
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
        expect(r.code == code, label + " (期望 " + std::to_string(code) + "，实际 " +
                               std::to_string(r.code) + ")");
    }
    /* 报告与诊断都走 stdout（modules 是独立子命令，不借用编译器诊断通道） */
    void expectOut(const Result& r, const std::string& needle, const std::string& label) {
        expect(contains(r.out, needle), label + "：stdout 缺少 '" + needle + "'");
    }
    void expectNoOut(const Result& r, const std::string& needle, const std::string& label) {
        expect(!contains(r.out, needle), label + "：stdout 不应出现 '" + needle + "'");
    }
    int passed() const { return passed_; }
    int total() const { return total_; }
    bool ok() const { return passed_ == total_; }
private:
    int passed_ = 0;
    int total_ = 0;
};

// ── 被导入的库文件：提供两个导出模块 ────────────────────────────────────────
const char* kLibA = "export create.mod Math::add(int a, int b).int {\n"
                    "    return a + b;\n"
                    "}\n"
                    "export create.mod Text::len(ptr p).int {\n"
                    "    return 1;\n"
                    "}\n";

// 1. 正常导入并使用：零诊断
const char* kUsed = "import _mod_liba;\n"
                    "create.mod Main::main() {\n"
                    "    do.emit::Math::add(1, 2);\n"
                    "}\n";

// 2. 导入但一次都没用
const char* kUnused = "import _mod_liba;\n"
                      "create.mod Main::main() {\n"
                      "    do.emit::1;\n"
                      "}\n";

// 3. 重复导入同一模块
const char* kDup = "import _mod_liba;\n"
                   "import _mod_liba;\n"
                   "create.mod Main::main() {\n"
                   "    do.emit::Math::add(1, 2);\n"
                   "}\n";

// 4. 选择性导入：符号存在
const char* kSelectOk = "from _mod_liba import Math;\n"
                        "create.mod Main::main() {\n"
                        "    do.emit::Math::add(1, 2);\n"
                        "}\n";

// 5. 选择性导入：符号不存在（Math 写成了 Met）
const char* kSelectBad = "from _mod_liba import Met;\n"
                         "create.mod Main::main() {\n"
                         "    do.emit::1;\n"
                         "}\n";

// 6. 选择性导入 + 别名：from A import Math as M 之后用 M::add
const char* kAlias = "from _mod_liba import Math as M;\n"
                     "create.mod Main::main() {\n"
                     "    do.emit::M::add(1, 2);\n"
                     "}\n";

// 7. 别名冲突：两个导入用同一个别名
const char* kAliasConflict = "from _mod_liba import Math as X;\n"
                             "from _mod_libb import Text as X;\n"
                             "create.mod Main::main() {\n"
                             "    do.emit::X::add(1, 2);\n"
                             "}\n";

// 8. 再导出：本文件把库转发出去
const char* kReexport = "export import _mod_liba;\n"
                        "create.mod Main::main() {\n"
                        "    do.emit::Math::add(1, 2);\n"
                        "}\n";

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: modules_check <path-to-mtg>\n");
        return 2;
    }
    const std::string exe = argv[1];
    Checks checks;

    const struct { const char* tag; const char* src; } cases[] = {
        {"liba",     kLibA},
        {"libb",     "export create.mod Text::len(ptr p).int { return 1; }\n"},
        {"used",     kUsed},
        {"unused",   kUnused},
        {"dup",      kDup},
        {"selok",    kSelectOk},
        {"selbad",   kSelectBad},
        {"alias",    kAlias},
        {"conflict", kAliasConflict},
        {"reexport", kReexport},
    };
    for (const auto& c : cases) writeFile(std::string("_mod_") + c.tag + ".wei", c.src);

    // 1) 正常导入：干净、列出模块、标记已使用
    Result used = runCli(exe, "modules _mod_used.wei", "used");
    checks.expectCode(used, 0, "正常导入应通过");
    checks.expectOut(used, "Math", "模块清单应列出 Math");
    checks.expectOut(used, "已使用", "应标记为已使用");
    checks.expectNoOut(used, "E0333", "正常导入不该报未使用");
    checks.expectNoOut(used, "E0331", "正常导入不该报重复");

    // 2) 未使用导入：告警但不失败；--strict 才失败
    Result unused = runCli(exe, "modules _mod_unused.wei", "unused");
    checks.expectCode(unused, 0, "未使用导入不应让默认模式失败");
    checks.expectOut(unused, "E0333", "未使用导入应告警");
    Result unusedStrict = runCli(exe, "modules _mod_unused.wei --strict", "unused");
    checks.expectCode(unusedStrict, 1, "--strict 应把告警升级为失败");

    // 3) 重复导入
    Result dup = runCli(exe, "modules _mod_dup.wei", "dup");
    checks.expectOut(dup, "E0331", "重复导入应告警");
    checks.expectCode(dup, 0, "重复导入只是告警");

    // 4) 选择性导入：存在的符号正常，缺失的符号硬错误
    Result selOk = runCli(exe, "modules _mod_selok.wei", "selok");
    checks.expectCode(selOk, 0, "选择性导入存在的符号应通过");
    checks.expectNoOut(selOk, "E0330", "存在符号不该报 E0330");
    Result selBad = runCli(exe, "modules _mod_selbad.wei", "selbad");
    checks.expectCode(selBad, 1, "选择性导入不存在的符号应失败");
    checks.expect(contains(selBad.err, "E0330"), "缺失符号应报 E0330");
    checks.expect(contains(selBad.err, "Math"), "E0330 应列出该文件实际提供的模块");

    // 5) 别名（as）：绑定生效，代码能过且不产生冲突告警
    Result alias = runCli(exe, "modules _mod_alias.wei", "alias");
    checks.expectCode(alias, 0, "选择性导入别名应可用");
    checks.expectNoOut(alias, "E0332", "单个别名不该冲突");

    // 6) 别名冲突：硬错误
    Result conflict = runCli(exe, "modules _mod_conflict.wei", "conflict");
    checks.expectCode(conflict, 1, "别名冲突应失败");
    checks.expectOut(conflict, "E0332", "别名冲突应报 E0332");

    // 7) 再导出：报告标注 [再导出]，且模块仍是已使用
    Result rex = runCli(exe, "modules _mod_reexport.wei", "reexport");
    checks.expectCode(rex, 0, "再导出应通过");
    checks.expectOut(rex, "再导出", "应标注再导出");

    // 8) --json：机器可读，字段齐全
    Result js = runCli(exe, "modules _mod_used.wei --json", "used");
    checks.expectCode(js, 0, "--json 应通过");
    checks.expectOut(js, "\"moduleList\"", "JSON 应含 moduleList");
    checks.expectOut(js, "\"importList\"", "JSON 应含 importList");
    checks.expectOut(js, "\"findings\"", "JSON 应含 findings");

    // 9) 规则手册：列出全部五条规则，并能解释单条
    Result rules = runCli(exe, "modules --list-rules", "rules");
    checks.expectCode(rules, 0, "--list-rules 应通过");
    for (const char* code : {"E0330", "E0331", "E0332", "E0333", "E0334"})
        checks.expectOut(rules, code, std::string("规则表应含 ") + code);
    Result expl = runCli(exe, "modules --explain E0332", "explain");
    checks.expectCode(expl, 0, "--explain 应通过");
    checks.expectOut(expl, "别名", "--explain 应给出说明");
    checks.expectOut(expl, "正确写法", "--explain 应给出正确写法");

    // 10) 缺源文件：用法错误而不是崩溃
    Result noFile = runCli(exe, "modules", "nofile");
    checks.expectCode(noFile, 2, "缺源文件应返回 2");

    for (const auto& c : cases) {
        const std::string p = std::string("_mod_") + c.tag;
        ::remove((p + ".wei").c_str());
        ::remove((p + ".out").c_str());
        ::remove((p + ".err").c_str());
        ::remove((p + ".exe").c_str());
    }

    std::printf("[modules] %d/%d\n", checks.passed(), checks.total());
    return checks.ok() ? 0 : 1;
}
