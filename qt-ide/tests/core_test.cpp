// Unit tests for the Qt-free core. Build with:
//   g++ -std=c++17 -O2 -I../src ../src/wei_core.cpp core_test.cpp -o core_test.exe
#include "wei_core.h"

#include <iostream>
#include <string>
#include <vector>

static int g_fail = 0;
static int g_pass = 0;

static void check(bool ok, const std::string& name, const std::string& detail = "") {
    if (ok) { ++g_pass; std::cout << "  PASS  " << name << "\n"; }
    else { ++g_fail; std::cout << "  FAIL  " << name << (detail.empty() ? "" : " -> " + detail) << "\n"; }
}

static char kindChar(wei::TokenKind k) {
    switch (k) {
    case wei::TokenKind::Keyword: return 'K';
    case wei::TokenKind::Type: return 'T';
    case wei::TokenKind::Builtin: return 'B';
    case wei::TokenKind::String: return 'S';
    case wei::TokenKind::Number: return 'N';
    case wei::TokenKind::Comment: return 'C';
    case wei::TokenKind::Operator: return 'O';
    case wei::TokenKind::Punct: return 'P';
    case wei::TokenKind::Function: return 'F';
    case wei::TokenKind::Ident: return 'I';
    default: return '_';
    }
}

static std::string tokenDump(const std::string& line, wei::Dialect d) {
    std::string r;
    for (const auto& t : wei::tokenizeLine(line, d)) {
        r += kindChar(t.kind);
        r += "{"; r += t.text; r += "}";
    }
    return r;
}

static const char* kE0277 =
    "error[E0277]: '?' can only be used in a Result-returning function\n"
    "  --> H:/mtg/ide/workspace/e0277.wei:7:36\n"
    "  = source: main file\n"
    "  |\n"
    " 7 |     create.int v = Math::div(10, 2)?;\n"
    "  |                                    ^ no place to propagate\n"
    "  = help: change the function to return .Result\n"
    "  = 阶段: 类型与可见性 [6/8]\n"
    "  = 继续: 重新执行 mtg build\n"
    "warning[E0103]: unexpected token\n"
    "  --> H:/mtg/ide/workspace/x.wei:12:5\n";

int main() {
    std::cout << "== wei_core unit tests ==\n";

    const std::string dump = tokenDump("create.mod Main::main() {", wei::Dialect::Wei27);
    check(dump.find("K{create}") != std::string::npos, "wei27 keyword create", dump);
    check(dump.find("F{Main}") != std::string::npos, "wei27 module name -> function", dump);
    check(dump.find("F{main}") != std::string::npos, "wei27 entry -> function", dump);
    check(dump.find("O{::}") != std::string::npos, "wei27 scope operator", dump);

    check(tokenDump("    do.emit::\"Hello\"; // hi", wei::Dialect::Wei27).find("S{\"Hello\"}") != std::string::npos,
          "string literal");
    check(tokenDump("    do.emit::\"Hello\"; // hi", wei::Dialect::Wei27).find("C{// hi}") != std::string::npos,
          "line comment");
    check(tokenDump("create.int n = 0x2A;", wei::Dialect::Wei27).find("N{0x2A}") != std::string::npos,
          "hex number");
    check(tokenDump("create.int n = 5;", wei::Dialect::Wei27).find("T{int}") != std::string::npos,
          "type keyword");
    check(tokenDump("create.bigint a = 1;", wei::Dialect::Wei27).find("T{bigint}") != std::string::npos,
          "builtin bigint type");
    const std::string bigZh = tokenDump("巨数 大整数", wei::Dialect::Chinese);
    check(bigZh.find("T{巨数}") != std::string::npos, "Chinese bigint alias 巨数", bigZh);
    check(bigZh.find("T{大整数}") != std::string::npos, "Chinese bigint alias 大整数", bigZh);

    const std::string zh = tokenDump("创建.模块 Main::main() {", wei::Dialect::Chinese);
    check(zh.find("K{创建}") != std::string::npos, "Chinese keyword 创建", zh);
    check(zh.find("F{Main}") != std::string::npos, "ASCII identifier stays a symbol in Chinese dialect", zh);
    const std::string zh2 = tokenDump("输出 \"你好\";", wei::Dialect::Chinese);
    check(zh2.find("B{输出}") != std::string::npos, "Chinese builtin 输出", zh2);

    // 依赖管理特有关键字（中文别名 → 高亮为关键字）
    const std::string dep = tokenDump("依赖 需 供给 提供 包 用 引入", wei::Dialect::Chinese);
    check(dep.find("K{依赖}") != std::string::npos, "Chinese keyword 依赖", dep);
    check(dep.find("K{需}") != std::string::npos, "Chinese keyword 需", dep);
    check(dep.find("K{供给}") != std::string::npos, "Chinese keyword 供给", dep);
    check(dep.find("K{提供}") != std::string::npos, "Chinese keyword 提供", dep);
    check(dep.find("K{包}") != std::string::npos, "Chinese keyword 包", dep);
    check(dep.find("K{用}") != std::string::npos, "Chinese keyword 用", dep);
    check(dep.find("K{引入}") != std::string::npos, "Chinese keyword 引入", dep);

    // 优先队列标准库中文别名（高亮为关键字）
    const std::string pq = tokenDump("优先队列 建 大小 零素 顶 推 弹 清 回收", wei::Dialect::Chinese);
    check(pq.find("K{优先队列}") != std::string::npos, "Chinese keyword 优先队列", pq);
    check(pq.find("K{建}") != std::string::npos, "Chinese keyword 建", pq);
    check(pq.find("K{大小}") != std::string::npos, "Chinese keyword 大小", pq);
    check(pq.find("K{零素}") != std::string::npos, "Chinese keyword 零素", pq);
    check(pq.find("K{顶}") != std::string::npos, "Chinese keyword 顶", pq);
    check(pq.find("K{推}") != std::string::npos, "Chinese keyword 推", pq);
    check(pq.find("K{弹}") != std::string::npos, "Chinese keyword 弹", pq);
    check(pq.find("K{清}") != std::string::npos, "Chinese keyword 清", pq);
    check(pq.find("K{回收}") != std::string::npos, "Chinese keyword 回收", pq);

    const std::string wy = tokenDump("吾有一數 曰甲。其值為十。書之甲。", wei::Dialect::Classical);
    std::cout << "  (classical dump) " << wy << "\n";
    check(wy.find("K{吾有一數}") != std::string::npos, "classical declaration", wy);
    check(wy.find("K{書之}") != std::string::npos, "classical output phrase", wy);
    check(wy.find("N{十}") != std::string::npos, "classical numeral is a number", wy);
    check(wy.find("P{。}") != std::string::npos, "classical punctuation", wy);
    check(wy.find("I{甲}") != std::string::npos, "classical variable name", wy);

    // 简体文言关键字与新增规则
    const std::string wy2 = tokenDump("吾有一数 曰甲 曰三。", wei::Dialect::Classical);
    check(wy2.find("K{吾有一数}") != std::string::npos, "simplified classical declaration", wy2);
    const std::string wy3 = tokenDump("每当 甲 不大于 五 {", wei::Dialect::Classical);
    check(wy3.find("K{每当}") != std::string::npos, "simplified classical while", wy3);
    check(wy3.find("K{不大于}") != std::string::npos, "simplified classical compare", wy3);
    check(wei::dialectFromKey("wy") == wei::Dialect::Classical, "dialectFromKey wy alias");

    auto diags = wei::parseDiagnostics(kE0277);
    check(diags.size() == 2, "two diagnostics parsed", std::to_string(diags.size()));
    if (diags.size() >= 2) {
        check(diags[0].code == "E0277", "first code E0277", diags[0].code);
        check(diags[0].severity == "error", "first severity error", diags[0].severity);
        check(diags[0].line == 7 && diags[0].col == 36, "first location 7:36",
              std::to_string(diags[0].line) + ":" + std::to_string(diags[0].col));
        check(diags[0].file.find("e0277.wei") != std::string::npos, "source file captured", diags[0].file);
        check(diags[0].help.size() == 1, "help line captured");
        check(!diags[0].stage.empty(), "stage line captured");
        check(diags[0].raw.find("^ no place") != std::string::npos, "raw block kept");
        check(diags[1].severity == "warning" && diags[1].line == 12, "second diagnostic location");
    }

    check(wei::normalizeOutput("Hello\r\nWorld  \n\n") == "Hello\nWorld",
          "normalizeOutput CRLF + trailing blanks", wei::normalizeOutput("Hello\r\nWorld  \n\n"));
    check(wei::normalizeOutput("42") == "42", "normalizeOutput simple");
    check(wei::normalizeOutput(std::string("A\0B\n", 4)) == "AB", "normalizeOutput drops NUL");

    const std::string src = "create.mod Main::main() {\n    part calc {\n        int base = 40;\n    }\n}\n";
    auto symbols = wei::outline(src);
    check(symbols.size() == 2, "outline finds 2 symbols", std::to_string(symbols.size()));
    if (!symbols.empty()) check(symbols[0].name == "Main::main" && symbols[0].line == 1, "outline first symbol");
    if (symbols.size() > 1) check(symbols[1].name == "calc" && symbols[1].kind == "part", "outline part symbol");

    auto c = wei::completions("cre", wei::Dialect::Wei27, src);
    bool hasCreate = false;
    for (const auto& x : c) if (x.label == "create") hasCreate = true;
    check(hasCreate, "completion contains create");
    check(wei::completions("__", wei::Dialect::Wei27, "").size() >= 5, "builtin completions");
    check(wei::completions("数组", wei::Dialect::Wei27, "").size() >= 1, "snippet completion by label");

    check(wei::snippets().size() == 10, "10 snippets");
    check(std::string(wei::dialectArg(wei::Dialect::Chinese)) == "zh", "Chinese -std alias");
    check(std::string(wei::dialectArg(wei::Dialect::Classical)) == "wenyan", "Classical -std alias");
    check(std::string(wei::dialectArg(wei::Dialect::Wei27)).empty(), "Wei27 has no -std flag");
    check(wei::dialectFromKey("wenyan") == wei::Dialect::Classical, "dialectFromKey");
    check(wei::htmlEscape("<a & \"b\">") == "&lt;a &amp; &quot;b&quot;&gt;", "htmlEscape");

    std::cout << "\n== " << g_pass << " passed, " << g_fail << " failed ==\n";
    return g_fail ? 1 : 0;
}
