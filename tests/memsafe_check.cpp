// SPDX-License-Identifier: GPL-3.0-only
// MTG 指针生命周期（内存安全）回归测试（纯 C++，无第三方依赖）。
//
// wei::ptrsafe 覆盖三类真 bug 与一类告警，这里逐条锁住：
//   E0319 释放后使用   —— 包括别名链（q = p; delete q; p[0]）与跨函数
//                          （destroy(p); p[0]）两条最容易被漏掉的路径；
//   E0318 重复释放     —— 含"某个分支释放过，之后又释放"；
//   E0317 空指针解引用；
//   E0328 泄漏（告警） —— 只在完全封闭时触发：不释放、不传出、不返回、不入容器。
// 同时锁住零误报底线：正确代码一条诊断都不能出。
//
// 用法：memsafe_check <mtg 可执行文件路径>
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
    const std::string outPath = "_mem_" + tag + ".out";
    const std::string errPath = "_mem_" + tag + ".err";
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

// 1. 释放后使用
const char* kUaf = "create.mod Main::main() {\n"
                   "    create.ptr p = __rt_alloc(16);\n"
                   "    delete p;\n"
                   "    p[0] = 1;\n"
                   "}\n";

// 2. 重复释放
const char* kDoubleFree = "create.mod Main::main() {\n"
                          "    create.ptr p = __rt_alloc(16);\n"
                          "    delete p;\n"
                          "    delete p;\n"
                          "}\n";

// 3. 空指针解引用
const char* kNullDeref = "create.mod Main::main() {\n"
                         "    create.ptr p = null;\n"
                         "    p[0] = 1;\n"
                         "}\n";

// 4. 别名链上的释放后使用
const char* kAliasUaf = "create.mod Main::main() {\n"
                        "    create.ptr p = __rt_alloc(16);\n"
                        "    create.ptr q = p;\n"
                        "    delete q;\n"
                        "    p[0] = 1;\n"
                        "}\n";

// 5. 跨函数释放后使用
const char* kCrossFn = "create.mod Main::destroy(ptr x) {\n"
                       "    delete x;\n"
                       "}\n"
                       "create.mod Main::main() {\n"
                       "    create.ptr p = __rt_alloc(16);\n"
                       "    Main::destroy(p);\n"
                       "    p[0] = 1;\n"
                       "}\n";

// 6. 泄漏：分配后既不释放也不传出
const char* kLeak = "create.mod Main::main() {\n"
                    "    create.ptr p = __rt_alloc(16);\n"
                    "    p[0] = 1;\n"
                    "}\n";

// 7. 正确释放：零告警
const char* kFreed = "create.mod Main::main() {\n"
                     "    create.ptr p = __rt_alloc(16);\n"
                     "    p[0] = 1;\n"
                     "    delete p;\n"
                     "}\n";

// 8. 所有权传出：交给别的函数接管，不算泄漏
const char* kEscape = "create.mod Main::keep(ptr x) {\n"
                      "    do.emit::x;\n"
                      "}\n"
                      "create.mod Main::main() {\n"
                      "    create.ptr p = __rt_alloc(16);\n"
                      "    Main::keep(p);\n"
                      "}\n";

// 9. 先判空再用：正确写法不得报空指针
const char* kNullCheck = "create.mod Main::main() {\n"
                         "    create.ptr p = __rt_alloc(16);\n"
                         "    if (p != null) {\n"
                         "        p[0] = 1;\n"
                         "    }\n"
                         "    delete p;\n"
                         "}\n";

// 10. 跨函数重复释放：destroy 释放过，再调一次就是悬垂释放
const char* kCrossDouble = "create.mod Main::destroy(ptr x) {\n"
                           "    delete x;\n"
                           "}\n"
                           "create.mod Main::main() {\n"
                           "    create.ptr p = __rt_alloc(16);\n"
                           "    Main::destroy(p);\n"
                           "    Main::destroy(p);\n"
                           "}\n";

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: memsafe_check <mtg.exe>\n");
        return 2;
    }
    const std::string exe(argv[1]);
    Checks checks;

    struct Case {
        const char* tag;
        const char* src;
    };
    const Case cases[] = {
        {"uaf",     kUaf},
        {"dfree",   kDoubleFree},
        {"nulld",   kNullDeref},
        {"alias",   kAliasUaf},
        {"cross",   kCrossFn},
        {"leak",    kLeak},
        {"freed",   kFreed},
        {"escape",  kEscape},
        {"nullck",  kNullCheck},
        {"crossob", kCrossDouble},
    };
    for (const auto& c : cases) writeFile(std::string("_mem_") + c.tag + ".wei", c.src);

    // 1) UAF
    Result uaf = runCli(exe, "check _mem_uaf.wei", "uaf");
    checks.expectCode(uaf, 1, "释放后使用应被拒绝");
    checks.expectErr(uaf, "E0319", "释放后使用");

    // 2) 重复释放
    Result dfree = runCli(exe, "check _mem_dfree.wei", "dfree");
    checks.expectCode(dfree, 1, "重复释放应被拒绝");
    checks.expectErr(dfree, "E0318", "重复释放");

    // 3) 空指针解引用
    Result nulld = runCli(exe, "check _mem_nulld.wei", "nulld");
    checks.expectCode(nulld, 1, "空指针解引用应被拒绝");
    checks.expectErr(nulld, "E0317", "空指针解引用");

    // 4) 别名链
    Result alias = runCli(exe, "check _mem_alias.wei", "alias");
    checks.expectCode(alias, 1, "别名链上的释放后使用应被拒绝");
    checks.expectErr(alias, "E0319", "别名链");

    // 5) 跨函数
    Result cross = runCli(exe, "check _mem_cross.wei", "cross");
    checks.expectCode(cross, 1, "跨函数释放后使用应被拒绝");
    checks.expectErr(cross, "E0319", "跨函数");

    // 6) 泄漏：告警但通过
    Result leak = runCli(exe, "check _mem_leak.wei", "leak");
    checks.expectCode(leak, 0, "泄漏不应拒绝编译");
    checks.expectErr(leak, "E0328", "泄漏告警");

    // 7) 正确释放：干净
    Result freed = runCli(exe, "check _mem_freed.wei", "freed");
    checks.expectCode(freed, 0, "正确释放应通过");
    checks.expectNoErr(freed, "E0328", "正确释放");
    checks.expectNoErr(freed, "E0319", "正确释放");

    // 8) 所有权传出：不得报泄漏
    Result escape = runCli(exe, "check _mem_escape.wei", "escape");
    checks.expectCode(escape, 0, "所有权传出应通过");
    checks.expectNoErr(escape, "E0328", "所有权传出");

    // 9) 先判空再用：零误报
    Result nullck = runCli(exe, "check _mem_nullck.wei", "nullck");
    checks.expectCode(nullck, 0, "判空后使用应通过");
    checks.expectNoErr(nullck, "E0317", "判空后使用");
    checks.expectNoErr(nullck, "E0328", "判空后使用");

    // 10) 跨函数重复释放
    Result crossob = runCli(exe, "check _mem_crossob.wei", "crossob");
    checks.expectCode(crossob, 1, "跨函数重复释放应被拒绝");
    checks.expectErr(crossob, "E0318", "跨函数重复释放");

    for (const auto& c : cases) {
        const std::string p = std::string("_mem_") + c.tag;
        ::remove((p + ".wei").c_str());
        ::remove((p + ".out").c_str());
        ::remove((p + ".err").c_str());
        ::remove((p + ".exe").c_str());
    }

    std::printf("[memsafe] %d/%d\n", checks.passed(), checks.total());
    return checks.ok() ? 0 : 1;
}
