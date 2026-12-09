// SPDX-License-Identifier: GPL-3.0-only
// MTG "找不到类型"诊断回归测试（纯 C++，无第三方依赖）。
//
// 背景：类型名写错过去有两条互不相干的路径——Parser 的 die("create 后的类型
// 未知 'xxx'") 落到 classify 后被通用 "类型" 分支误判成 E0308（类型不匹配），
// TypeChecker 的 10 处抛错则是裸 runtime_error，最终被兜底成 E0000。
// 两种修法完全不同的问题共用两个错误码，IDE 和 CI 都无法按码过滤。
//
// 本测试锁住：
//   1. E0412 进入错误码手册，explain 可读且大小写不敏感；
//   2. 手册自检（发射码 ↔ CodeDoc）仍然一一对应；
//   3. 拼错类型名得到 E0412 与最接近的拼写候选，而不是 E0308 / E0000；
//   4. --json 输出可解析的 code/line/col，文本输出不带 ANSI 转义；
//   5. 合法源码照常通过，check 只读、不产出可执行文件，坏参数仍退出 2。
//
// 用法：type_name_check <mtg 可执行文件路径>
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
    const std::string outPath = "_tn_" + tag + ".out";
    const std::string errPath = "_tn_" + tag + ".err";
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
        std::fprintf(stderr, "用法: type_name_check <mtg 可执行文件路径>\n");
        return 1;
    }
    const std::string exe = argv[1];

    // ── 性质 1：手册登记 E0412，四栏齐全，大小写容错 ────────────────
    {
        const Result r = runCli(exe, "explain E0412", "explain");
        check(r.code == 0, "explain E0412 退出 0");
        check(contains(r.out, "error[E0412]"), "E0412 手册标题正确");
        check(contains(r.out, "成因") && contains(r.out, "错误示例") && contains(r.out, "修复"),
              "E0412 含成因/示例/修复三栏");
        check(!contains(r.out, "未知错误码"), "E0412 不再误报未知码");
    }
    {
        const Result r = runCli(exe, "explain e0412", "explain_lower");
        check(r.code == 0 && contains(r.out, "error[E0412]"), "小写 e0412 等价于 E0412");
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

    // ── 性质 3/4：拼错类型名的诊断码、建议、位置与输出洁净度 ──────────
    writeFile("_tn_bad.wei",
              "create.mod Main::main() {\n"
              "    create.boool flag = true;\n"
              "}\n");
    {
        const Result r = runCli(exe, "check _tn_bad.wei", "bad_text");
        check(r.code == 1, "拼错类型名 check 退出 1");
        check(contains(r.err, "E0412"), "文本诊断带 E0412 码");
        check(!contains(r.err, "E0308") && !contains(r.err, "E0000"),
              "不再误判为 E0308 / E0000");
        check(contains(r.err, "bool"), "给出最接近的类型候选 bool");
        check(!contains(r.err, "\033["), "重定向后无 ANSI 转义");
    }
    {
        const Result r = runCli(exe, "check _tn_bad.wei --json", "bad_json");
        check(r.code == 1, "JSON 模式退出 1");
        check(contains(r.out, "\"code\":\"E0412\""), "JSON 的 code 字段为 E0412");
        check(contains(r.out, "\"line\":2") && contains(r.out, "\"col\":"),
              "JSON 含出错行列");
        check(contains(r.out, "\"phase\":\"parse\""), "JSON 阶段停在 parse");
    }

    // TypeChecker 出口：函数返回类型可以写成任意 Ident，因此能走到富诊断，
    // 而不是在 parse 阶段就被挡住。两条路径必须给出同一个 E0412。
    writeFile("_tn_ret.wei",
              "create.mod Main::f().boool {\n"
              "    return 0;\n"
              "}\n"
              "create.mod Main::main() {\n"
              "    create.int x = 0;\n"
              "}\n");
    {
        const Result r = runCli(exe, "check _tn_ret.wei --json", "bad_ret");
        check(r.code == 1, "返回类型拼错 check 退出 1");
        check(contains(r.out, "\"code\":\"E0412\""), "TypeChecker 出口同样报 E0412");
        check(contains(r.out, "\"phase\":\"types\""), "富诊断阶段为 types");
    }

    // ── 性质 5：合法源码通过、只读、参数校验未放宽 ────────────────────
    writeFile("_tn_good.wei",
              "create.mod Main::main() {\n"
              "    create.bool flag = true;\n"
              "}\n");
    {
        const Result r = runCli(exe, "check _tn_good.wei", "good");
        check(r.code == 0, "合法源码 check 退出 0");
        check(contains(r.out, "未生成可执行文件"), "check 明确声明只读");
    }
    {
        const Result r = runCli(exe, "check _tn_bad.wei --bogus", "badopt");
        check(r.code == 2, "未知选项仍退出 2");
        check(contains(r.err, "bogus"), "未知选项仍给出具体提示");
    }
    {
        std::ifstream exeProduced("a.exe", std::ios::binary);
        check(!exeProduced.good(), "check 未在仓库根生成 a.exe");
    }

    std::remove("_tn_bad.wei");
    std::remove("_tn_ret.wei");
    std::remove("_tn_good.wei");

    std::printf("\n类型名诊断回归: %d 项失败\n", failures);
    return failures ? 1 : 0;
}
