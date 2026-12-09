// SPDX-License-Identifier: GPL-3.0-only
// MTG 确定性赋值（未初始化变量）回归测试（纯 C++，无第三方依赖）。
//
// 锁住 wei::defuse 的四类判定，以及最容易退化的两件事：
//   1. 确定未赋值 -> E0325，退出 1（编译必须被拒绝，不能只是告警）；
//   2. 分支/循环只赋了一边 -> E0326 告警，但**退出 0**（不能把可能写成必然）；
//   3. 两支都赋值 / 顺序赋值 -> 零告警零错误（零误报是本检查器的底线）；
//   4. check 与 build 判定一致（同一个源文件两条路径结论必须相同）。
//
// 用法：defuse_check <mtg 可执行文件路径>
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
    const std::string outPath = "_dfu_" + tag + ".out";
    const std::string errPath = "_dfu_" + tag + ".err";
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
    void expectErr(const Result& r, const std::string& needle, const std::string& label) {
        expect(contains(r.err, needle), label + "：stderr 缺少 '" + needle + "'");
    }
    void expectNoErr(const Result& r, const std::string& needle, const std::string& label) {
        expect(!contains(r.err, needle), label + "：stderr 不应出现 '" + needle + "'");
    }
    int passed() const { return passed_; }
    int total() const { return total_; }
    bool ok() const { return passed_ == total_; }
private:
    int passed_ = 0;
    int total_ = 0;
};

// ── 样例 ──────────────────────────────────────────────────────────────
// 1. 确定未初始化：声明后从未赋值就读。
const char* kUninit = "create.mod Main::main() {\n"
                      "    create.int x;\n"
                      "    do.emit::x;\n"
                      "}\n";

// 2. 自增式读取：右值里的 x 与目标里的 x 是同一次读取。
const char* kSelfRef = "create.mod Main::main() {\n"
                       "    create.int x;\n"
                       "    x = x + 1;\n"
                       "    do.emit::x;\n"
                       "}\n";

// 3. 只有一条分支赋值：可能未初始化，告警但不拒绝。
const char* kOneBranch = "create.mod Main::main() {\n"
                         "    create.int x;\n"
                         "    if (1 > 0) { x = 1; }\n"
                         "    do.emit::x;\n"
                         "}\n";

// 4. 两支都赋值：确定已初始化，零告警。
const char* kBothBranch = "create.mod Main::main() {\n"
                          "    create.int x;\n"
                          "    if (1 > 0) { x = 1; } else { x = 2; }\n"
                          "    do.emit::x;\n"
                          "}\n";

// 5. 循环体内赋值：循环次数来自形参，编译期无法展开，只能告警。
//    注意不能写 `while (i < 3)`：foldProgram 会把这种确定性循环在编译期
//    求值掉，循环消失后赋值就成了直线代码，x 也确实是确定已初始化 ——
//    那种情况下不告警才是对的，用例必须用无法折叠的循环。
const char* kLoopBody = "create.mod Main::fill(int n) {\n"
                        "    create.int x;\n"
                        "    create.int i = 0;\n"
                        "    while (i < n) { x = 1; i = i + 1; }\n"
                        "    do.emit::x;\n"
                        "}\n"
                        "create.mod Main::main() {\n"
                        "    Main::fill(3);\n"
                        "}\n";

// 6. 顺序赋值：先赋值再读，必须零告警。
const char* kSeq = "create.mod Main::main() {\n"
                   "    create.int x;\n"
                   "    x = 7;\n"
                   "    do.emit::x;\n"
                   "}\n";

// 7. 形参：调用方必须给值，天然已初始化。
const char* kParam = "create.mod Main::show(int n) {\n"
                     "    do.emit::n;\n"
                     "}\n"
                     "create.mod Main::main() {\n"
                     "    Main::show(1);\n"
                     "}\n";

// 8. 标量 bool：与 int 走同一条判定路径，赋值后读取必须干净。
const char* kBool = "create.mod Main::main() {\n"
                    "    create.bool b;\n"
                    "    b = true;\n"
                    "    do.emit::b;\n"
                    "}\n";

// 9. 数组先声明后写元素：存储本身存在，读基址不算未初始化。
const char* kArray = "create.mod Main::main() {\n"
                     "    create.int a[4];\n"
                     "    a[0] = 1;\n"
                     "    do.emit::a[0];\n"
                     "}\n";

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: defuse_check <mtg.exe>\n");
        return 2;
    }
    const std::string exe(argv[1]);
    Checks checks;

    struct Case {
        const char* tag;
        const char* src;
    };
    const Case cases[] = {
        {"uninit",   kUninit},
        {"selfref",  kSelfRef},
        {"onebr",    kOneBranch},
        {"bothbr",   kBothBranch},
        {"loopbody", kLoopBody},
        {"seq",      kSeq},
        {"param",    kParam},
        {"bool",     kBool},
        {"array",    kArray},
    };
    for (const auto& c : cases) writeFile(std::string("_dfu_") + c.tag + ".wei", c.src);

    // 1) 确定未初始化：check 退出 1，报 E0325。
    Result uninit = runCli(exe, "check _dfu_uninit.wei", "uninit");
    checks.expectCode(uninit, 1, "确定未初始化应被拒绝");
    checks.expectErr(uninit, "E0325", "确定未初始化");
    checks.expectErr(uninit, "未初始化", "确定未初始化措辞");

    // 2) 自增式读取同样要报（右值先读，不是"马上要赋值"就放行）。
    Result selfref = runCli(exe, "check _dfu_selfref.wei", "selfref");
    checks.expectCode(selfref, 1, "x = x + 1 的读应被拒绝");
    checks.expectErr(selfref, "E0325", "自增式读取");

    // 3) 单分支赋值：只说"可能"，退出 0，告警号是 E0326。
    Result onebr = runCli(exe, "check _dfu_onebr.wei", "onebr");
    checks.expectCode(onebr, 0, "单分支赋值不应拒绝编译");
    checks.expectErr(onebr, "E0326", "单分支赋值");
    checks.expectNoErr(onebr, "E0325", "单分支赋值不得升级为错误");

    // 4) 双分支赋值：零告警（零误报底线）。
    Result bothbr = runCli(exe, "check _dfu_bothbr.wei", "bothbr");
    checks.expectCode(bothbr, 0, "双分支赋值应通过");
    checks.expectNoErr(bothbr, "E0325", "双分支赋值");
    checks.expectNoErr(bothbr, "E0326", "双分支赋值");

    // 5) 循环体内赋值：循环可能零次执行，告警但通过。
    Result loopbody = runCli(exe, "check _dfu_loopbody.wei", "loopbody");
    checks.expectCode(loopbody, 0, "循环体内赋值不应拒绝编译");
    checks.expectErr(loopbody, "E0326", "循环体内赋值");

    // 6) 顺序赋值：必须干净。
    Result seq = runCli(exe, "check _dfu_seq.wei", "seq");
    checks.expectCode(seq, 0, "顺序赋值应通过");
    checks.expectNoErr(seq, "E0325", "顺序赋值");
    checks.expectNoErr(seq, "E0326", "顺序赋值");

    // 7) 形参不得被当成未初始化。
    Result param = runCli(exe, "check _dfu_param.wei", "param");
    checks.expectCode(param, 0, "形参读取应通过");
    checks.expectNoErr(param, "E0325", "形参");
    checks.expectNoErr(param, "E0326", "形参");

    // 8) 标量 bool：赋值后读取必须干净。
    Result st = runCli(exe, "check _dfu_bool.wei", "bool");
    checks.expectCode(st, 0, "聚合/推导变量应通过");
    checks.expectNoErr(st, "E0325", "聚合变量");

    // 9) 数组：写元素不要求基址先有值。
    Result arr = runCli(exe, "check _dfu_array.wei", "array");
    checks.expectCode(arr, 0, "数组元素写入应通过");
    checks.expectNoErr(arr, "E0325", "数组基址");

    // 10) build 与 check 判定一致：同一个坏源文件两条路径都必须失败。
    Result bUninit = runCli(exe, "build _dfu_uninit.wei -o _dfu_bad.exe", "buninit");
    checks.expectCode(bUninit, 1, "build 也必须拒绝未初始化读取");
    checks.expectErr(bUninit, "E0325", "build 路径");

    // 清理
    for (const auto& c : cases) {
        const std::string p = std::string("_dfu_") + c.tag;
        ::remove((p + ".wei").c_str());
        ::remove((p + ".out").c_str());
        ::remove((p + ".err").c_str());
        ::remove((p + ".exe").c_str());
    }
    ::remove("_dfu_bad.exe");

    std::printf("[defuse] %d/%d\n", checks.passed(), checks.total());
    return checks.ok() ? 0 : 1;
}
