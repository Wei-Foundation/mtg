// SPDX-License-Identifier: GPL-3.0-only
// MTG 模块契约诊断回归测试（纯 C++，无第三方依赖）。
//
// 背景：`impl 接口 for 模块` 的签名检查发生在所有顶层声明解析完之后，
// 旧实现用 `die(all, cur())` 报错，cur() 恒为 EOF。于是：
//   · 诊断指向文件末尾，IDE 无法跳到出错的 impl；
//   · classify 按消息里偶然出现的词分类，"缺少函数" 被归成 E0104
//     （括号未闭合），"参数类型不符" 被归成 E0308（类型不匹配）。
// 另外 impls_ 以接口名为键，同一接口对不同模块的多条 impl 会被
// 静默合并/覆盖，静态派发目标由"后写的那条"决定。
//
// 本测试锁住：
//   1. E0413 进入手册、大小写容错，发射码与手册一一对应；
//   2. 契约错统一 E0413，不再误判为 E0104 / E0308 / E0000；
//   3. 主标签落在 impl 声明行，而不是 EOF；
//   4. 重复 impl 与多目标歧义都明确拒绝并给出候选；
//   5. 合法声明式满足照常通过，check 只读、坏参数仍退出 2。
//
// 用法：contract_diagnostics_check <mtg 可执行文件路径>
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

// 与仓库其它 CLI 测试约定一致：路径不带空格，命令不加外层引号
// （MinGW 经 cmd.exe /c 会剥离首尾引号）。
Result runCli(const std::string& exe, const std::string& args, const std::string& tag) {
    const std::string outPath = "_cd_" + tag + ".out";
    const std::string errPath = "_cd_" + tag + ".err";
    const std::string cmd = exe + " " + args + " > " + outPath + " 2> " + errPath;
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
    std::remove(outPath.c_str());
    std::remove(errPath.c_str());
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

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary);
    f << text;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "用法: contract_diagnostics_check <mtg 可执行文件路径>\n");
        return 1;
    }
    const std::string exe = argv[1];

    // ── 性质 1：手册登记 E0413，四栏齐全，大小写容错 ────────────────
    {
        const Result r = runCli(exe, "explain E0413", "explain");
        check(r.code == 0, "explain E0413 退出 0");
        check(contains(r.out, "error[E0413]"), "E0413 手册标题正确");
        check(contains(r.out, "成因") && contains(r.out, "错误示例") && contains(r.out, "修复"),
              "E0413 含成因/示例/修复三栏");
        check(!contains(r.out, "未知错误码"), "E0413 不再误报未知码");
    }
    {
        const Result r = runCli(exe, "explain e0413", "explain_lower");
        check(r.code == 0 && contains(r.out, "error[E0413]"), "小写 e0413 等价于 E0413");
    }

    // ── 性质 2：发射码清单与手册同步 ──────────────────────────────────
    {
        const Result r = runCli(exe, "--list-codes --check", "audit");
        check(r.code == 0, "手册自检退出 0");
        check(contains(r.out, "未登记 0") && contains(r.out, "未引用 0"),
              "手册与发射码双向对齐：未登记 0 / 未引用 0（新增错误码 E0316 后仍成立）");
        check(!contains(r.err, "缺失手册条目") && !contains(r.err, "孤立手册条目"),
              "自检无缺失/孤立条目");
    }

    // ── 性质 3：缺函数的契约错，码与位置都要正确 ──────────────────────
    writeFile("_cd_missing.wei",
              "trait Shape { func area(int x).int; }\n"
              "create.mod Geo::other(int x).int { return x; }\n"
              "impl Shape for Geo { }\n"
              "create.mod Main::main() { }\n");
    {
        const Result r = runCli(exe, "check _cd_missing.wei --json", "missing_json");
        check(r.code == 1, "契约不满足 check 退出 1");
        check(contains(r.out, "\"code\":\"E0413\""), "JSON 的 code 为 E0413");
        check(contains(r.out, "\"line\":3") , "主标签指向第 3 行的 impl，而非 EOF");
        check(contains(r.out, "缺少函数"), "诊断点名缺哪个函数");
        check(!contains(r.out, "\"code\":\"E0104\"")
              && !contains(r.out, "\"code\":\"E0308\"")
              && !contains(r.out, "\"code\":\"E0000\""),
              "不再误判为 E0104 / E0308 / E0000");
    }
    {
        const Result r = runCli(exe, "check _cd_missing.wei", "missing_text");
        check(r.code == 1 && contains(r.err, "E0413"), "文本诊断同样带 E0413");
        check(!contains(r.err, "\033["), "重定向后无 ANSI 转义");
    }

    // ── 性质 4：重复 impl 与多目标歧义 ────────────────────────────────
    writeFile("_cd_dup.wei",
              "trait Shape { func area(int x).int; }\n"
              "create.mod Geo::area(int x).int { return x; }\n"
              "impl Shape for Geo { }\n"
              "impl Shape for Geo { }\n"
              "create.mod Main::main() { }\n");
    {
        const Result r = runCli(exe, "check _cd_dup.wei --json", "dup");
        check(r.code == 1 && contains(r.out, "\"code\":\"E0413\""),
              "重复 impl 报 E0413");
        check(contains(r.out, "重复 impl"), "重复 impl 有明确说明");
    }

    writeFile("_cd_multi.wei",
              "trait Shape { func area(int x).int; }\n"
              "create.mod Geo::area(int x).int { return x; }\n"
              "create.mod Other::area(int x).int { return x; }\n"
              "impl Shape for Geo { }\n"
              "impl Shape for Other { }\n"
              "create.mod Main::main() { }\n");
    {
        const Result r = runCli(exe, "check _cd_multi.wei --json", "multi");
        check(r.code == 1 && contains(r.out, "\"code\":\"E0413\""),
              "多目标歧义报 E0413");
        check(contains(r.out, "同时被") && contains(r.out, "Geo") && contains(r.out, "Other"),
              "歧义诊断列出全部候选目标");
        check(!contains(r.out, "\"code\":\"E0205\""),
              "不再是转发函数重复定义的假错误");
    }

    // ── 性质 5：合法契约通过、只读、参数校验未放宽 ────────────────────
    writeFile("_cd_good.wei",
              "trait Shape { func area(int x).int; }\n"
              "create.mod Geo::area(int x).int { return x; }\n"
              "impl Shape for Geo { }\n"
              "create.mod Main::main() { }\n");
    {
        const Result r = runCli(exe, "check _cd_good.wei", "good");
        check(r.code == 0, "合法声明式满足 check 退出 0");
        check(contains(r.out, "未生成可执行文件"), "check 明确声明只读");
    }
    {
        const Result r = runCli(exe, "check _cd_missing.wei --bogus", "badopt");
        check(r.code == 2, "未知选项仍退出 2");
        check(contains(r.err, "bogus"), "未知选项仍给出具体提示");
    }
    {
        std::ifstream exeProduced("a.exe", std::ios::binary);
        check(!exeProduced.good(), "check 未在仓库根生成 a.exe");
    }

    std::remove("_cd_missing.wei");
    std::remove("_cd_dup.wei");
    std::remove("_cd_multi.wei");
    std::remove("_cd_good.wei");

    std::printf("\n模块契约诊断回归: %d 项失败\n", failures);
    return failures ? 1 : 0;
}
