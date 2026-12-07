// BlockFlow - Qt-free core implementation.
#include "wei_core.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <unordered_set>

namespace wei {
namespace {

std::vector<std::string> splitWords(const char* text) {
    std::vector<std::string> out;
    std::string cur;
    for (const char* p = text; *p; ++p) {
        unsigned char c = static_cast<unsigned char>(*p);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            if (!cur.empty()) { out.push_back(cur); cur.clear(); }
        } else {
            cur.push_back(static_cast<char>(c));
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::unordered_set<std::string> splitToSet(const char* text);

const std::vector<std::string>& kwWei27() {
    static const std::vector<std::string> v = splitWords(R"WEI(
create func int bool double char omni ptr if else for while loop return
true false null require stat mod emit part access adv public private struct do recv
newline outlb match auto compiletime tuple type co async await macro contract import
from as and or not is in of when then forall exists cast typeof sizeof new delete own
i8 i16 i32 i64 u8 u16 u32 u64 f32 f64 bigint export pub package use declare define init
deinit self super root extern static asm try catch throw const defer inline union
switch case default enum lambda ref mut move alignof alignas volatile operator
thread lock atomic trait impl mixin protocol with compose embed extend derive
reflect link lib library dynamic feature cfg has version platform arch build
target annotate attribute deprecated moduleinfo meta doc signature header forward
depends provides expose internal hidden fileprivate moduleprivate open final sealed
qualified unqualified importall reexport entry teardown outer break continue yield
)WEI");
    return v;
}

const std::vector<std::string>& kwChinese() {
    static const std::vector<std::string> v = splitWords(R"ZH(
创建 函数 整型 浮点 布尔 文本 万能 指针 如果 否则 遍历 循环 重复 返回
真 假 包含 统计 模块 部件 访问 高级 结构 空 换行 匹配 公开 私有 自动 编译期 元组 类型
协程 异步 等待 宏 契约 导入 来自 作为 与 或 非 是 在 的 当 则 对所有 存在 转换
类型Of 大小Of 新建 释放 让出 产出 输出 输入 加以 減以 乘以 除以 加 減 减 乘 除
取餘 取余 餘 余 不等於 不等于 不大於 不小于 大於 大于 小於 小于 等於 等于
依赖 需 供给 提供 包 用 引入
巨数 大整数
优先队列 建 大小 零素 顶 推 弹 清 回收
。 ， 、 「 」 『 』
)ZH");
    return v;
}

const std::vector<std::string>& kwClassical() {
    static const std::vector<std::string> v = splitWords(R"WY(
吾有一數 吾有一術 吾有一爻 吾有一浮 吾有一言 吾有一物 吾有一指 吾有一元 吾有一模
吾有一数 吾有一术 今有一模 今有一数 今有一术
今有一數 今有一術 今有一爻 今有一浮 今有一言 今有一物 今有一指 今有一元 吾有 今有
一數 一術 一爻 一浮 一言 一物 一指 一元 一数 一术 名之曰 曰 其值為 其值为 為是 為 为 乃 即
若非 若 設若 设若 假令 苟 誠 诚 否則也 否則 否则 不然 抑或
每當 每当 當 当 遍歷 遍历 遍 凡有 凡是 凡
其中有 中有 其有 止於此 歸 归 還 还 書之 書 书 輸出 输出 輸入 输入 取入
且 與 或 非 陽 陰 真 假 加以 減以 乘以 除以 加 減 减 乘 除 取餘 取余 餘 余
不大於 不大于 不小於 不小于 大於 大于 多於 多于 勝於 胜于 小於 小于 少於 少于 不及
不等於 不等于 等於 等于 至 到 模塊 模块
之 者 也 焉 矣 其 此 而 於 于 夫 盖 蓋 故 是以 凡此 負 负 巨数 大整数 。 ， 、 「 」 『 』
)WY");
    return v;
}

const std::unordered_set<std::string>& kwSet() {
    static const std::unordered_set<std::string> s(kwWei27().begin(), kwWei27().end());
    return s;
}
const std::unordered_set<std::string>& typeSet() {
    static const std::unordered_set<std::string> s = splitToSet("int bool double char omni ptr tuple func auto i8 i16 i32 i64 u8 u16 u32 u64 f32 f64 bigint");
    return s;
}
std::unordered_set<std::string> splitToSet(const char* text) {
    auto v = splitWords(text);
    return std::unordered_set<std::string>(v.begin(), v.end());
}
const std::unordered_set<std::string>& literalSet() {
    static const std::unordered_set<std::string> s = splitToSet("true false null outlb newline Result Ok Err");
    return s;
}
const std::unordered_set<std::string>& cjkTypeSet() {
    static const std::unordered_set<std::string> s = splitToSet("整型 浮点 布尔 文本 万能 指针 元组 函数 一數 一術 一爻 一浮 一言 一物 一指 一元 一数 一术 巨数 大整数");
    return s;
}
const std::unordered_set<std::string>& cjkBuiltinSet() {
    static const std::unordered_set<std::string> s = splitToSet("输出 輸出 输入 輸入 换行 书 書 取入");
    return s;
}
const std::unordered_set<std::string>& punctCjkSet() {
    static const std::unordered_set<std::string> s = splitToSet("。 ， 、 「 」 『 』");
    return s;
}
const std::unordered_set<std::string>& dialectWordSet(Dialect d) {
    static const std::unordered_set<std::string> empty;
    static const std::unordered_set<std::string> zh(kwChinese().begin(), kwChinese().end());
    static const std::unordered_set<std::string> wy(kwClassical().begin(), kwClassical().end());
    return d == Dialect::Chinese ? zh : (d == Dialect::Classical ? wy : empty);
}

const std::vector<std::string>& builtinList() {
    static const std::vector<std::string> v = splitWords(R"BI(
__command_line __exit __byte_at __store_byte __rt_alloc __rt_free __read_file
__write_file __file_open __file_close __file_write __mulhi __umulhi __mullo
__umullo __addc __subb __thread
)BI");
    return v;
}

const std::vector<std::string>& operatorList() {
    static std::vector<std::string> v = [] {
        std::vector<std::string> a = splitWords(R"OP(
:: >= <= == != ++ -- += -= *= /= %= && || << >> .. -> => ? + - * / % = < > ! & | ^ ~ : ; , . ( ) { } [ ] @ # $
)OP");
        std::sort(a.begin(), a.end(), [](const std::string& x, const std::string& y) {
            return x.size() > y.size();
        });
        return a;
    }();
    return v;
}

/* ---------- UTF-8 helpers ---------- */

size_t utf8Len(unsigned char c) {
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}
uint32_t codePoint(const std::string& s, size_t i) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) return c;
    size_t n = utf8Len(c);
    uint32_t cp = c & (0x7F >> n);
    for (size_t k = 1; k < n && i + k < s.size(); ++k)
        cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
    return cp;
}
bool isCjk(uint32_t cp) {
    return (cp >= 0x3400 && cp <= 0x9FFF) || (cp >= 0xF900 && cp <= 0xFAFF)
        || (cp >= 0x3000 && cp <= 0x303F) || (cp >= 0xFF00 && cp <= 0xFFEF);
}
// Han characters only - CJK punctuation must not be swallowed into identifier runs.
bool isHan(uint32_t cp) {
    return (cp >= 0x3400 && cp <= 0x9FFF) || (cp >= 0xF900 && cp <= 0xFAFF);
}
bool isCjkNumeral(const std::string& s) {
    static const std::unordered_set<std::string> digits = splitToSet("零 一 二 三 四 五 六 七 八 九 十 百 千 萬 万 兩 两");
    if (s.empty()) return false;
    size_t i = 0;
    while (i < s.size()) {
        size_t n = utf8Len(static_cast<unsigned char>(s[i]));
        if (i + n > s.size()) return false;
        if (!digits.count(s.substr(i, n))) return false;
        i += n;
    }
    return true;
}
bool hasNonAscii(const std::string& s) {
    for (unsigned char c : s) if (c >= 0x80) return true;
    return false;
}
bool asciiIdentStart(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}
bool asciiIdent(char c) { return asciiIdentStart(c) || (c >= '0' && c <= '9'); }
bool asciiDigit(char c) { return c >= '0' && c <= '9'; }
bool isPunctuation(char c) {
    return c == '(' || c == ')' || c == '{' || c == '}' || c == '[' || c == ']'
        || c == ';' || c == ',' || c == '.';
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && static_cast<unsigned char>(s[a]) <= ' ') ++a;
    while (b > a && static_cast<unsigned char>(s[b - 1]) <= ' ') --b;
    return s.substr(a, b - a);
}
std::string lower(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return r;
}
bool allDigits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) if (!asciiDigit(c)) return false;
    return true;
}

TokenKind classifyWord(const std::string& w, Dialect d) {
    if (kwSet().count(w))
        return typeSet().count(w) ? TokenKind::Type
                                 : (literalSet().count(w) ? TokenKind::Builtin : TokenKind::Keyword);
    if (!hasNonAscii(w)) return TokenKind::Ident;
    if (d == Dialect::Chinese) {
        if (cjkTypeSet().count(w)) return TokenKind::Type;
        if (cjkBuiltinSet().count(w) || punctCjkSet().count(w)) return TokenKind::Builtin;
        return TokenKind::Keyword;
    }
    if (d == Dialect::Classical) {
        if (cjkTypeSet().count(w)) return TokenKind::Type;
        if (punctCjkSet().count(w)) return TokenKind::Punct;
        return TokenKind::Keyword;
    }
    return TokenKind::Ident;
}

} // namespace

/* ---------- public tables ---------- */

const char* dialectName(Dialect d) {
    switch (d) {
    case Dialect::Chinese: return "中文";
    case Dialect::Classical: return "文言";
    default: return "Wei 27";
    }
}
const char* dialectKey(Dialect d) {
    switch (d) {
    case Dialect::Chinese: return "zh";
    case Dialect::Classical: return "wenyan";
    default: return "wei27";
    }
}
const char* dialectArg(Dialect d) {
    switch (d) {
    case Dialect::Chinese: return "zh";
    case Dialect::Classical: return "wenyan";
    default: return "";
    }
}
Dialect dialectFromKey(const std::string& key) {
    if (key == "zh" || key == "chinese" || key == "cn") return Dialect::Chinese;
    if (key == "wenyan" || key == "classical" || key == "wy") return Dialect::Classical;
    return Dialect::Wei27;
}
const std::vector<std::string>& keywords(Dialect d) {
    switch (d) {
    case Dialect::Chinese: return kwChinese();
    case Dialect::Classical: return kwClassical();
    default: return kwWei27();
    }
}
const std::vector<std::string>& builtins() { return builtinList(); }

const std::vector<Snippet>& snippets() {
    static const std::vector<Snippet> v = {
        { "Hello World", "最小可运行程序 · wei27",
          "create.mod Main::main() {\n    do.emit::\"Hello, World!\";\n}\n", Dialect::Wei27 },
        { "数组求和", "for + 数组 · wei27",
          "create.mod Main::main() {\n    create.int n = 5;\n    create.int squares[5];\n\n"
          "    for <i>; i <= n; i++ {\n        squares[i - 1] = i * i;\n    }\n\n"
          "    for <i>; i <= n; i++ {\n        do.emit::squares[i - 1];\n    }\n}\n", Dialect::Wei27 },
        { "Result 与 ?", "错误传播链 · wei27",
          "create.mod Math::div(int a, int b).Result {\n    if (b == 0) { return -7; }\n    return a / b;\n}\n\n"
          "create.mod Math::safe(int a, int b).Result {\n    create.int v = Math::div(a, b)?;\n    return v + 100;\n}\n\n"
          "create.mod Main::main().Result {\n    create.int v = Math::safe(20, 0)?;\n    do.emit::v;\n    return 0;\n}\n", Dialect::Wei27 },
        { "模块与部件", "part 成员访问 · wei27",
          "create.mod Demo {\n    part calc {\n        int base = 40;\n        int extra = 2;\n    }\n}\n\n"
          "create.mod Main::main() {\n    do.emit::Demo>calc.base;\n    do.emit::Demo>calc.extra;\n}\n", Dialect::Wei27 },
        { "函数与递归", "create.func · wei27",
          "create.mod Math::fact(int n).int {\n    if (n <= 1) { return 1; }\n    return n * Math::fact(n - 1);\n}\n\n"
          "create.mod Main::main() {\n    do.emit::Math::fact(6);\n}\n", Dialect::Wei27 },
        { "中文 Hello", "中文方言 · zh",
          "创建.模块 Main::main() {\n    创建.整型 n = 3;\n    输出 \"你好，维语言！\";\n    输出 n;\n}\n", Dialect::Chinese },
        { "文言 Hello", "文言方言 · wenyan",
          "create.mod Main::main() {\n    吾有一數 曰甲。其值為十。書之甲。\n}\n", Dialect::Classical },
        { "简体文言", "文言方言 · wenyan（简体 + 模块函数）",
          "吾有一術 曰數學::進(int n).int {\n    歸 n 加 一。\n}\n\n"
          "create.mod Main::main() {\n    吾有一数 曰甲 曰三。\n"
          "    若 甲 不大于 五 {\n        書之 \"小於等於五\"。\n"
          "    } 否则 {\n        書之 \"大於五\"。\n    }\n"
          "    書之 數學::進(甲)。\n}\n", Dialect::Classical },
        { "内建大整数", "任意精度整数 · bigint（无需 import）",
          "create.mod Main::main() {\n"
          "    create.bigint a = 1;\n"
          "    create.int i = 0;\n"
          "    while (i < 200) {\n        a = a * 2;\n        i = i + 1;\n    }\n"
          "    do.emit::a;\n"
          "    do.emit::a / 1000000007;\n"
          "    do.emit::a % 1000000007;\n"
          "}\n", Dialect::Wei27 },
        { "优先队列", "二叉堆最大堆 · import pq",
          "import pq;\n\ncreate.mod Main::main() {\n"
          "    create.ptr h = PQ::alloc(16);\n"
          "    PQ::push(h, 5);\n    PQ::push(h, 2);\n    PQ::push(h, 9);\n"
          "    do.emit::PQ::size(h);\n    do.emit::PQ::top(h);\n"
          "    do.emit::PQ::pop(h);\n"
          "    PQ::free(h);\n}\n", Dialect::Wei27 },
    };
    return v;
}

/* ---------- tokenizer ---------- */

std::vector<Token> tokenizeLine(const std::string& line, Dialect d) {
    std::vector<Token> out;
    auto push = [&](TokenKind k, const std::string& v) {
        if (v.empty()) return;
        if (out.size() && out.back().kind == k && k == TokenKind::Plain)
            out.back().text += v;
        else
            out.push_back({ k, v });
    };
    const auto& words = dialectWordSet(d);
    size_t i = 0;
    const size_t n = line.size();

    while (i < n) {
        unsigned char c = static_cast<unsigned char>(line[i]);

        if (c == ' ' || c == '\t' || c == '\r') {
            size_t j = i + 1;
            while (j < n && (line[j] == ' ' || line[j] == '\t' || line[j] == '\r')) ++j;
            push(TokenKind::Plain, line.substr(i, j - i));
            i = j; continue;
        }
        if (c == '/' && i + 1 < n && line[i + 1] == '/') {
            push(TokenKind::Comment, line.substr(i));
            break;
        }
        if (c == '"' || c == '\'') {
            const char quote = static_cast<char>(c);
            size_t j = i + 1;
            while (j < n) {
                if (line[j] == '\\') { j += (j + 1 < n) ? 2 : 1; continue; }
                if (line[j] == quote) { ++j; break; }
                ++j;
            }
            push(TokenKind::String, line.substr(i, j - i));
            i = j; continue;
        }
        if (asciiDigit(line[i])) {
            size_t j = i + 1;
            while (j < n && (asciiIdent(line[j]) || line[j] == '.' || line[j] == 'x' || line[j] == 'X')) ++j;
            push(TokenKind::Number, line.substr(i, j - i));
            i = j; continue;
        }
        if (asciiIdentStart(line[i])) {
            size_t j = i + 1;
            while (j < n && asciiIdent(line[j])) ++j;
            std::string w = line.substr(i, j - i);
            TokenKind k = classifyWord(w, d);
            if (w.rfind("__", 0) == 0) k = TokenKind::Builtin;
            if (k == TokenKind::Ident) {
                bool call = (j < n && line[j] == '(');
                if (!call && j + 2 < n && line.compare(j, 2, "::") == 0) {
                    size_t q = j + 2;
                    while (q < n && asciiIdent(line[q])) ++q;
                    size_t r = q;
                    while (r < n && (line[r] == ' ' || line[r] == '\t')) ++r;
                    call = q > j + 2 && r < n && line[r] == '(';
                }
                if (call) k = TokenKind::Function;
            }
            push(k, w);
            i = j; continue;
        }
        if (c >= 0x80) {
            uint32_t cp = codePoint(line, i);
            if (isCjk(cp)) {
                // Longest dialect word match, up to 6 CJK characters.
                std::string best;
                size_t bestEnd = i;
                size_t p = i;
                for (int k = 0; k < 6 && p < n; ++k) {
                    size_t q = p + utf8Len(static_cast<unsigned char>(line[p]));
                    if (q > n) break;
                    std::string cand = line.substr(i, q - i);
                    if (words.count(cand)) { best = cand; bestEnd = q; }
                    p = q;
                }
                if (!best.empty()) {
                    push(classifyWord(best, d), best);
                    i = bestEnd; continue;
                }
                size_t j = i;
                while (j < n) {
                    unsigned char b = static_cast<unsigned char>(line[j]);
                    if (b < 0x80 || !isHan(codePoint(line, j))) break;
                    j += utf8Len(b);
                }
                std::string run = line.substr(i, j - i);
                push(d == Dialect::Classical && isCjkNumeral(run) ? TokenKind::Number : TokenKind::Ident, run);
                i = j; continue;
            }
            size_t q = i + utf8Len(c);
            push(TokenKind::Plain, line.substr(i, q - i));
            i = q; continue;
        }

        bool matched = false;
        for (const auto& op : operatorList()) {
            if (line.compare(i, op.size(), op) == 0) {
                TokenKind k = TokenKind::Operator;
                if (op.size() == 1 && isPunctuation(op[0])) k = TokenKind::Punct;
                if (punctCjkSet().count(op)) k = TokenKind::Punct;
                push(k, op);
                i += op.size();
                matched = true;
                break;
            }
        }
        if (!matched) { push(TokenKind::Plain, line.substr(i, 1)); ++i; }
    }
    return out;
}

/* ---------- diagnostics ---------- */

std::vector<Diagnostic> parseDiagnostics(const std::string& text) {
    std::vector<Diagnostic> items;
    std::vector<std::string> lines;
    {
        std::string cur;
        for (char c : text) {
            if (c == '\n') { if (!cur.empty() && cur.back() == '\r') cur.pop_back(); lines.push_back(cur); cur.clear(); }
            else cur.push_back(c);
        }
        if (!cur.empty()) { if (cur.back() == '\r') cur.pop_back(); lines.push_back(cur); }
    }

    int curIdx = -1;
    std::vector<std::string> rawLines;

    for (const std::string& line : lines) {
        std::string t = trim(line);
        bool isHeader = false;
        std::string severity;
        for (const char* s : { "error", "warning", "note" }) {
            size_t len = std::string(s).size();
            if (t.compare(0, len, s) == 0 && t.size() > len &&
                (t[len] == '[' || t[len] == ':' || t[len] == ' ')) {
                isHeader = true; severity = s; break;
            }
        }
        if (isHeader) {
            if (curIdx >= 0) {
                std::string joined;
                for (size_t k = 0; k < rawLines.size(); ++k) {
                    if (k) joined += "\n";
                    joined += rawLines[k];
                }
                while (!joined.empty() && (joined.back() == '\n' || joined.back() == '\r')) joined.pop_back();
                items[curIdx].raw = joined;
            }
            Diagnostic d;
            d.severity = severity;
            size_t colon = t.find(':');
            size_t lb = t.find('['), rb = t.find(']');
            if (lb != std::string::npos && rb != std::string::npos && rb < colon)
                d.code = t.substr(lb + 1, rb - lb - 1);
            if (colon != std::string::npos) d.message = trim(t.substr(colon + 1));
            items.push_back(d);
            curIdx = static_cast<int>(items.size()) - 1;
            rawLines = { line };
            continue;
        }
        if (curIdx < 0) continue;
        rawLines.push_back(line);

        size_t arrow = line.find("-->");
        if (arrow != std::string::npos && items[curIdx].line == 0) {
            std::string rest = line.substr(arrow + 3);
            size_t c2 = rest.rfind(':');
            if (c2 != std::string::npos) {
                std::string colStr = trim(rest.substr(c2 + 1));
                std::string left = rest.substr(0, c2);
                size_t c1 = left.rfind(':');
                if (c1 != std::string::npos) {
                    std::string lineStr = trim(left.substr(c1 + 1));
                    if (allDigits(colStr) && allDigits(lineStr)) {
                        items[curIdx].file = trim(left.substr(0, c1));
                        items[curIdx].line = std::atoi(lineStr.c_str());
                        items[curIdx].col = std::atoi(colStr.c_str());
                    }
                }
            }
        }
        auto field = [&](const char* key, std::string& target) {
            size_t p = line.find(key);
            if (p != std::string::npos) target = trim(line.substr(p + std::string(key).size()));
        };
        // help lines are collected separately; other fields use the generic extractor.
        size_t hp = line.find("= help:");
        if (hp != std::string::npos) items[curIdx].help.push_back(trim(line.substr(hp + 7)));
        field("= 阶段:", items[curIdx].stage);
        field("= 预判:", items[curIdx].prediction);
        field("= 继续:", items[curIdx].next);
    }
    if (curIdx >= 0) {
        std::string joined;
        for (size_t k = 0; k < rawLines.size(); ++k) {
            if (k) joined += "\n";
            joined += rawLines[k];
        }
        while (!joined.empty() && (joined.back() == '\n' || joined.back() == '\r')) joined.pop_back();
        items[curIdx].raw = joined;
    }
    return items;
}

std::string normalizeOutput(const std::string& text) {
    std::string s;
    s.reserve(text.size());
    for (char c : text) {
        if (c == '\0') continue;
        s.push_back(c);
    }
    // CRLF -> LF
    std::string t;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\r' && i + 1 < s.size() && s[i + 1] == '\n') continue;
        t.push_back(s[i]);
    }
    // trim trailing whitespace per line
    std::vector<std::string> lines;
    std::string cur;
    for (char c : t) {
        if (c == '\n') {
            while (!cur.empty() && static_cast<unsigned char>(cur.back()) <= ' ') cur.pop_back();
            lines.push_back(cur); cur.clear();
        } else cur.push_back(c);
    }
    while (!cur.empty() && static_cast<unsigned char>(cur.back()) <= ' ') cur.pop_back();
    lines.push_back(cur);
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i) out += "\n";
        out += lines[i];
    }
    return out;
}

/* ---------- completions ---------- */

std::vector<Completion> completions(const std::string& prefix, Dialect d, const std::string& code) {
    std::string p = lower(prefix);
    std::vector<Completion> list;
    std::unordered_set<std::string> seen;
    auto add = [&](const std::string& label, const std::string& insert,
                   const std::string& detail, const std::string& kind,
                   int score, bool labelOnly) {
        std::string key = label + "|" + insert;
        if (seen.count(key)) return;
        seen.insert(key);
        std::string l = lower(label), ins = lower(insert);
        if (!p.empty() && l.compare(0, p.size(), p) != 0 && (labelOnly || ins.compare(0, p.size(), p) != 0)) return;
        list.push_back({ label, insert, detail, kind });
        (void)score;
    };
    for (const auto& w : kwWei27())
        add(w, w, typeSet().count(w) ? "类型" : "关键字", "keyword", 3, false);
    for (const auto& w : builtinList()) add(w, w, "内置函数", "builtin", 4, false);
    if (d != Dialect::Wei27) {
        for (const auto& w : keywords(d))
            if (!punctCjkSet().count(w)) add(w, w, "方言关键字", "keyword", 3, false);
    }
    for (const auto& s : snippets()) add(s.label, s.text, s.detail, "snippet", 5, true);

    // identifiers used in the document
    std::unordered_set<std::string> ids;
    std::string cur;
    for (char c : code + " ") {
        if (asciiIdent(c)) cur.push_back(c);
        else {
            if (cur.size() >= 2 && !kwSet().count(cur)) ids.insert(cur);
            cur.clear();
        }
    }
    for (const auto& w : ids) add(w, w, "本文档标识符", "ident", 2, false);

    std::stable_sort(list.begin(), list.end(), [&](const Completion& a, const Completion& b) {
        auto rank = [&](const Completion& x) {
            int exact = lower(x.label).compare(0, p.size(), p) == 0 ? 0 : 1;
            int kind = x.kind == "snippet" ? 3 : x.kind == "builtin" ? 2 : x.kind == "ident" ? 0 : 1;
            return exact * 10 - kind;
        };
        if (rank(a) != rank(b)) return rank(a) < rank(b);
        return a.label < b.label;
    });
    if (list.size() > 60) list.resize(60);
    return list;
}

/* ---------- outline ---------- */

std::vector<Symbol> outline(const std::string& code) {
    static const std::vector<std::string> prefixes = {
        "create.mod ", "create.func ", "创建.模块 ", "创建.函数 ",
        "函数 ", "吾有一術 ", "part ", "部件 "
    };
    std::vector<Symbol> out;
    int lineNo = 1;
    size_t start = 0;
    for (size_t i = 0; i <= code.size(); ++i) {
        if (i != code.size() && code[i] != '\n') continue;
        std::string line = code.substr(start, i - start);
        std::string t = trim(line);
        for (const auto& pre : prefixes) {
            if (t.compare(0, pre.size(), pre) == 0) {
                std::string rest = t.substr(pre.size());
                std::string name;
                for (char c : rest) {
                    if (c == '(' || c == '{' || c == ' ' || c == '\t') break;
                    name.push_back(c);
                }
                // Drop a trailing classical full stop (U+3002, UTF-8 E3 80 82).
                while (name.size() >= 3 && name.compare(name.size() - 3, 3, "\xE3\x80\x82") == 0)
                    name.erase(name.size() - 3);
                if (!name.empty()) {
                    bool part = pre == "part " || pre == "部件 ";
                    out.push_back({ name, t, part ? "part" : "func", lineNo });
                }
                break;
            }
        }
        start = i + 1;
        ++lineNo;
    }
    return out;
}

std::string htmlEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&#39;"; break;
        default: out.push_back(c);
        }
    }
    return out;
}

} // namespace wei
