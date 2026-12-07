// SPDX-License-Identifier: GPL-3.0-only
// MTG `ranges` 整数区间证明引擎回归测试（纯 C++，无第三方依赖）。
//
// 锁定的行为：
//   1. --self-test / --list / --explain 无需源文件即可工作；
//   2. 常量溢出稳定报 R2001；
//   3. assume 收紧区间后不再误报除零（保守性）；
//   4. 常量断言失败报 R2008；
//   5. --json 输出 rule / severity / line / col / stats；
//   6. 分析只读：源文件字节不变，不生成可执行文件；
//   7. 参数错误退出 2，未知规则不会静默忽略。
//
// 用法：range_engine_check <mtg 可执行文件路径>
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

Result runCli(const std::string& exe, const std::string& args, const std::string& tag) {
    const std::string outPath = "_range_" + tag + ".out";
    const std::string errPath = "_range_" + tag + ".err";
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
        std::ifstream f(outPath.c_str(), std::ios::binary);
        std::ostringstream ss;
        ss << f.rdbuf();
        r.out = ss.str();
    }
    {
        std::ifstream f(errPath.c_str(), std::ios::binary);
        std::ostringstream ss;
        ss << f.rdbuf();
        r.err = ss.str();
    }
    std::remove(outPath.c_str());
    std::remove(errPath.c_str());
    return r;
}

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

int failures = 0;

void expect(bool ok, const std::string& what) {
    if (ok) {
        std::printf("  ok   %s\n", what.c_str());
    } else {
        std::printf("  FAIL %s\n", what.c_str());
        ++failures;
    }
}

std::string readFile(const std::string& path) {
    std::ifstream f(path.c_str(), std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream f(path.c_str(), std::ios::binary);
    f << text;
}

bool fileExists(const std::string& path) {
    std::ifstream f(path.c_str(), std::ios::binary);
    return f.good();
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("用法: range_engine_check <mtg 可执行文件>\n");
        return 1;
    }
    const std::string exe = argv[1];
    std::printf("=== MTG ranges 回归测试 ===\n");

    // 1. 内建自检
    {
        Result r = runCli(exe, "ranges --self-test", "selftest");
        expect(r.code == 0, "ranges --self-test 退出码 0");
        expect(contains(r.out, "ALL PASS"), "内建自检全部通过");
    }

    // 2. 规则目录
    {
        Result r = runCli(exe, "ranges --list", "list");
        expect(r.code == 0, "ranges --list 退出码 0");
        expect(contains(r.out, "R2001") && contains(r.out, "R2008"), "规则目录含关键条目");
    }
    {
        Result r = runCli(exe, "ranges --explain=r2001", "explain");
        expect(r.code == 0, "ranges --explain 大小写容错");
        expect(contains(r.out, "溢出"), "规则说明含成因");
    }

    // 3. 常量溢出
    {
        const std::string path = "_range_overflow.wei";
        writeFile(path, "x = 9223372036854775807 + 1;\n");
        Result r = runCli(exe, "ranges " + path, "overflow");
        expect(r.code == 1, "溢出诊断退出码 1");
        expect(contains(r.out, "[R2001]"), "报告 R2001");
        expect(contains(r.out, ":1:"), "定位到源文件行 1");
        std::remove(path.c_str());
    }

    // 4. assume 之后除法不再误报
    {
        const std::string path = "_range_assume.wei";
        writeFile(path,
                  "y = 10;\n"
                  "assume(y >= 2);\n"
                  "z = 100 / y;\n");
        Result r = runCli(exe, "ranges " + path, "assume");
        expect(r.code == 0, "已证明安全的除法退出码 0");
        expect(!contains(r.out, "R2002"), "assume 收紧后无除零误报");
        expect(contains(r.out, "已证明安全的运算: 2"), "统计已证明安全的运算");
        std::remove(path.c_str());
    }

    // 5. 断言必然失败
    {
        const std::string path = "_range_assert.wei";
        writeFile(path,
                  "a = 1;\n"
                  "assert(a == 2);\n");
        Result r = runCli(exe, "ranges " + path, "assert");
        expect(r.code == 1, "断言失败退出码 1");
        expect(contains(r.out, "[R2008]"), "报告 R2008");
        std::remove(path.c_str());
    }

    // 6. 循环区间证明
    {
        const std::string path = "_range_loop.wei";
        writeFile(path,
                  "i = 0;\n"
                  "while (i < 10) {\n"
                  "  i = i + 1;\n"
                  "}\n"
                  "assert(i >= 10);\n");
        Result r = runCli(exe, "ranges " + path, "loop");
        expect(r.code == 0, "循环后断言可证明，退出码 0");
        expect(!contains(r.out, "R2003"), "循环不变式推导后无未证明断言");
        std::remove(path.c_str());
    }

    // 7. JSON 结构
    {
        const std::string path = "_range_json.wei";
        writeFile(path, "x = 9223372036854775807 + 1;\n");
        Result r = runCli(exe, "ranges " + path + " --json", "json");
        expect(r.code == 1, "JSON 模式保持诊断退出码");
        expect(contains(r.out, "\"rule\":\"R2001\""), "JSON 含稳定规则 ID");
        expect(contains(r.out, "\"severity\":\"warning\""), "JSON 含严重级别");
        expect(contains(r.out, "\"line\":1"), "JSON 含行号");
        expect(contains(r.out, "\"proved_safe\""), "JSON 含统计字段");
        std::remove(path.c_str());
    }

    // 8. 参数校验
    {
        Result r = runCli(exe, "ranges --widen=1 --self-test", "badwiden");
        expect(r.code == 2, "--widen 越界退出 2");
    }
    {
        Result r = runCli(exe, "ranges --disable=R9999 --self-test", "badrule");
        expect(r.code == 2, "未知规则退出 2");
    }
    {
        Result r = runCli(exe, "ranges --bogus", "badopt");
        expect(r.code == 2, "未知选项退出 2");
    }

    // 9. 只读性
    {
        const std::string path = "_range_readonly.wei";
        const std::string text = "x = 1 + 2;\n";
        writeFile(path, text);
        Result r = runCli(exe, "ranges " + path, "readonly");
        expect(r.code == 0, "安全样例退出码 0");
        expect(readFile(path) == text, "源文件未被修改");
        expect(!fileExists("_range_readonly.exe"), "未生成可执行文件");
        std::remove(path.c_str());
    }

    std::printf("=== 结果: %d 项失败 ===\n", failures);
    return failures == 0 ? 0 : 1;
}
