// SPDX-License-Identifier: GPL-3.0-only
// MTG lint engine: source-level static analysis for Wei / BlockFlow.
//
// Design contract
// ---------------
// 1. This header is deliberately self contained.  It depends only on the
//    C++ standard library so that it can be included by the single-file
//    compiler without creating a link-cycle, and so that the rule logic can
//    be unit-tested in isolation.
// 2. The analyser is *read only*: it never writes the analysed source file,
//    never emits an executable, and never invokes the backend.
// 3. Rules are evidence driven.  Every finding carries a stable rule id, a
//    file/line/column anchor, a human readable message and a suggested fix.
//    IDEs may filter by id; CI may fail on a severity threshold.
// 4. Diagnostics are conservative: when the analyser cannot prove a problem
//    it says nothing.  False positives in a linter destroy trust much faster
//    than a few false negatives.
//
// The analyser is intentionally lexical rather than semantic.  MTG already
// has a full parser and type checker for semantic errors; lint covers the
// layer *above* them: suspicious constructs that compile perfectly well but
// are very likely bugs, plus style issues that a compiler should not reject.

#ifndef MTG_LINT_ENGINE_H
#define MTG_LINT_ENGINE_H

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace wei_lint {

// ---------------------------------------------------------------------------
// Rule catalogue
// ---------------------------------------------------------------------------

// Severity is stored as text so that it can be compared lexicographically in
// reports and exposed verbatim in JSON without a second translation table.
// The three levels are:
//   error   - almost certainly a bug; CI should fail
//   warning - very likely a bug or a real maintainability hazard
//   note    - style / readability; opt-in via --severity=note
struct Rule {
    const char* id;
    const char* title;
    const char* severity;
    const char* rationale;
    const char* suggestion;
    bool enabled_by_default;
};

inline const std::vector<Rule>& ruleCatalogue() {
    static const std::vector<Rule> catalogue = {
        {"W1001", "未使用的局部变量",
         "warning",
         "声明之后从未读取的局部变量通常意味着漏写了一行逻辑，或者赋值被后续代码覆盖。",
         "删除该声明，或在确实需要占位时使用 _ 作为名字。", true},
        {"W1002", "变量名遮蔽",
         "warning",
         "内层作用域复用外层名字后，读者很难判断后续引用指向哪一个；调试器也容易展示错误的值。",
         "给内层变量一个更具体的名字，例如把 a 改成 item_a。", true},
        {"W1003", "不可达代码",
         "warning",
         "return / break / continue 之后的语句永远不会执行，往往是复制粘贴后忘记删除。",
         "删除不可达语句，或把提前退出条件改成显式的 if/else。", true},
        {"W1004", "除数为字面量零",
         "error",
         "除法和取模的分母是字面量 0，运行时必然触发算术异常。",
         "检查分母拼写，或在运算前加入显式非零判断。", true},
        {"W1005", "变量与自身比较",
         "error",
         "x == x / x != x 形式的比较结果恒定，通常是指针别名或变量名写错。",
         "确认两侧本应比较的两个不同变量。", true},
        {"W1006", "空代码块",
         "note",
         "空块经常是尚未实现的分支，也可能是删空后留下的骨架。",
         "补上实现，或用注释明确说明这里是刻意的空操作。", true},
        {"W1007", "重复的条件分支",
         "error",
         "if / else if 链里出现完全相同的条件，后面的分支永远不会被选中。",
         "检查两个条件的变量是否写混。", true},
        {"W1008", "return 之后冗余的 else",
         "note",
         "if 分支以 return 结束时，else 只是增加了一层缩进，并没有表达额外控制流。",
         "去掉 else，把语句上移一层（早返回风格）。", true},
        {"W1009", "条件表达式中疑似赋值",
         "warning",
         "if / while 的条件里出现单个 =，多数情况下本意是比较。",
         "如果是比较请写 ==；如果确实要赋值，请拆成两条语句以免误读。", true},
        {"W1010", "自赋值",
         "warning",
         "x = x 不改变任何状态，通常意味着目标变量名写错。",
         "确认右侧应当使用的表达式。", true},
        {"W1011", "未使用的函数参数",
         "note",
         "形参在函数体内从未被读取，说明接口契约与实际实现已经偏离。",
         "删除该参数，或在参数名前加 _ 表示有意不用。", true},
        {"W1012", "有返回类型的函数可能缺少 return",
         "error",
         "函数声明了非 void 返回类型，但函数体里没有任何 return 语句。",
         "为所有控制流路径补上返回值。", true},
        {"W1013", "浮点数直接比较相等",
         "warning",
         "浮点运算存在舍入误差，== / != 的结果常常与数学直觉相反。",
         "比较差值是否小于一个明确选择的 epsilon。", true},
        {"W1014", "重复出现的长字符串字面量",
         "note",
         "同一长字符串出现三次以上，改动时容易漏改其中一处。",
         "提取为具名常量或模块级字符串。", true},
        {"W1015", "遗留的 TODO / FIXME 注释",
         "note",
         "未跟踪的临时注释会长期留在源码里，最终变成无人认领的欠款。",
         "转成带编号的任务，或补完实现后删除注释。", true},
        {"W1016", "行超过长度限制",
         "note",
         "过长的行让并排审阅和 diff 变得困难。",
         "在运算符或参数边界换行。", true},
        {"W1017", "行尾空白",
         "note",
         "行尾空格在版本控制里制造无意义 diff，某些编辑器还会自动改动它。",
         "删除行尾空白；mtg fmt 可自动完成。", true},
        {"W1018", "嵌套层次过深",
         "warning",
         "控制流嵌套过深时，读者需要同时记住多个条件才能理解最内层代码。",
         "用早返回、辅助函数或表驱动逻辑压平层级。", true},
        {"W1019", "函数体过长",
         "note",
         "过长的函数难以命名，也难以在单屏内理解。",
         "按职责拆成若干小函数。", true},
        {"W1020", "重复的 import",
         "warning",
         "同一模块被导入两次，会让依赖图和初始化顺序变得不清晰。",
         "删除重复行。", true},
        {"W1021", "空语句",
         "warning",
         "孤立的分号通常是多打了一个分号，会让循环体变成空体。",
         "删除多余的分号，并确认循环体确实存在。", true},
        {"W1022", "if / while 后紧跟空语句",
         "error",
         "条件后直接跟分号意味着语句体是空的，条件判断完全不起保护作用。",
         "删掉分号或补齐真正的语句体。", true},
        {"W1023", "链式比较",
         "warning",
         "a < b < c 在多数语言里会先算布尔值再与 c 比较，与数学写法语义不同。",
         "拆成 a < b && b < c。", true},
        {"W1024", "缩进风格不一致",
         "note",
         "同一文件混用 Tab 与空格时，不同编辑器的显示宽度不同。",
         "统一使用空格；mtg fmt 可自动完成。", true},
        {"W1025", "魔法数字重复出现",
         "note",
         "同一个没有名字的数字多次出现，修改业务规则时容易漏改。",
         "提取为具名常量，并在名字里写清含义。", true},
    };
    return catalogue;
}

inline const Rule* findRule(const std::string& id) {
    std::string upper = id;
    for (char& ch : upper) if (ch >= 'a' && ch <= 'z') ch = char(ch - 'a' + 'A');
    for (const Rule& r : ruleCatalogue()) {
        if (upper == r.id) return &r;
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// Lexical model
// ---------------------------------------------------------------------------

enum class Tk { Ident, Number, Str, Punct };

struct Tok {
    Tk kind = Tk::Punct;
    std::string text;
    int line = 0;
    int col = 0;
};

struct Comment {
    std::string text;
    int line = 0;
};

struct LexResult {
    std::vector<Tok> toks;
    std::vector<Comment> comments;
    std::vector<std::string> lines;
};

inline bool isIdentStart(unsigned char c) {
    return std::isalpha(c) != 0 || c == '_' || c >= 0x80;
}

inline bool isIdentCont(unsigned char c) {
    return std::isalnum(c) != 0 || c == '_' || c >= 0x80;
}

inline bool isDigitChar(char c) {
    return c >= '0' && c <= '9';
}

// A deliberately small lexer.  It recognises exactly what the lint rules
// need: identifiers (including UTF-8 Chinese identifiers), numeric and
// string literals, and punctuation.  Comments are collected separately so
// that suppression directives remain visible to the engine.
inline LexResult lexSource(const std::string& src) {
    LexResult out;
    {
        std::istringstream in(src);
        std::string line;
        while (std::getline(in, line)) out.lines.push_back(line);
        if (!src.empty() && src.back() == '\n') out.lines.push_back(std::string());
    }

    const std::string& s = src;
    size_t i = 0;
    int line = 1;
    int col = 1;
    auto advanceOne = [&]() {
        if (i >= s.size()) return;
        if (s[i] == '\n') { ++line; col = 1; } else { ++col; }
        ++i;
    };

    while (i < s.size()) {
        const char c = s[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v') {
            advanceOne();
            continue;
        }
        // Line comment: keep text for suppression and TODO rules.
        if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') {
            const int sl = line;
            const int sc = col;
            size_t start = i;
            while (i < s.size() && s[i] != '\n') advanceOne();
            Comment cm;
            cm.line = sl;
            cm.text = s.substr(start, i - start);
            cm.text += "@" + std::to_string(sc);
            out.comments.push_back(cm);
            continue;
        }
        // Block comment: may span lines; a single Comment record is emitted
        // for the first line and per-line records for continuation lines.
        if (c == '/' && i + 1 < s.size() && s[i + 1] == '*') {
            const int sl = line;
            advanceOne(); advanceOne();
            std::string buf("/*");
            while (i < s.size()) {
                if (s[i] == '*' && i + 1 < s.size() && s[i + 1] == '/') {
                    buf += "*/";
                    advanceOne(); advanceOne();
                    break;
                }
                if (s[i] == '\n') {
                    Comment cm; cm.line = line; cm.text = buf;
                    out.comments.push_back(cm);
                    buf.clear();
                } else {
                    buf += s[i];
                }
                advanceOne();
            }
            Comment cm; cm.line = sl; cm.text = buf;
            out.comments.push_back(cm);
            continue;
        }
        // String and character literals: escapes are consumed as a unit.
        if (c == '"' || c == '\'') {
            const char quote = c;
            const int sl = line;
            const int sc = col;
            std::string text;
            text += quote;
            advanceOne();
            while (i < s.size()) {
                if (s[i] == '\\' && i + 1 < s.size()) {
                    text += s[i];
                    advanceOne();
                    text += s[i];
                    advanceOne();
                    continue;
                }
                if (s[i] == quote) {
                    text += quote;
                    advanceOne();
                    break;
                }
                if (s[i] == '\n') break;  // unterminated literal; stop safely
                text += s[i];
                advanceOne();
            }
            Tok t; t.kind = Tk::Str; t.text = text; t.line = sl; t.col = sc;
            out.toks.push_back(t);
            continue;
        }
        // Numeric literal: digits, one optional dot, exponent and suffix.
        if (isDigitChar(c)) {
            const int sl = line;
            const int sc = col;
            std::string text;
            while (i < s.size() && (isDigitChar(s[i]) || s[i] == '.' ||
                                    s[i] == 'x' || s[i] == 'X' ||
                                    (s[i] >= 'a' && s[i] <= 'f') ||
                                    (s[i] >= 'A' && s[i] <= 'F') ||
                                    s[i] == 'e' || s[i] == 'E' ||
                                    s[i] == '+' || s[i] == '-')) {
                // Do not swallow a following arithmetic operator: a sign is
                // part of a number only directly after e/E/p/P.
                if ((s[i] == '+' || s[i] == '-') &&
                    !(text.size() >= 1 && (text.back() == 'e' || text.back() == 'E' ||
                                           text.back() == 'p' || text.back() == 'P'))) {
                    break;
                }
                text += s[i];
                advanceOne();
            }
            Tok t; t.kind = Tk::Number; t.text = text; t.line = sl; t.col = sc;
            out.toks.push_back(t);
            continue;
        }
        if (isIdentStart(static_cast<unsigned char>(c))) {
            const int sl = line;
            const int sc = col;
            std::string text;
            while (i < s.size() &&
                   isIdentCont(static_cast<unsigned char>(s[i]))) {
                text += s[i];
                advanceOne();
            }
            Tok t; t.kind = Tk::Ident; t.text = text; t.line = sl; t.col = sc;
            out.toks.push_back(t);
            continue;
        }
        // Punctuation: longest match first for multi-character operators.
        const int sl = line;
        const int sc = col;
        static const char* multi[] = {
            "::", "->", "=>", "==", "!=", "<=", ">=", "&&", "||",
            "++", "--", "+=", "-=", "*=", "/=", "%=", "<<", ">>",
            "...", "**", "??"
        };
        std::string picked;
        for (const char* m : multi) {
            size_t n = std::string(m).size();
            if (i + n <= s.size() && s.compare(i, n, m) == 0) {
                picked = m;
                break;
            }
        }
        if (picked.empty()) { picked = std::string(1, c); }
        for (size_t k = 0; k < picked.size(); ++k) advanceOne();
        Tok t; t.kind = Tk::Punct; t.text = picked; t.line = sl; t.col = sc;
        out.toks.push_back(t);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Line model and small helpers
// ---------------------------------------------------------------------------

struct Line {
    int no = 0;
    std::string raw;
    std::vector<Tok> toks;
    int depth = 0;       // brace depth *before* the first token on this line
    bool blank = true;
};

inline std::vector<Line> buildLines(const LexResult& lr) {
    std::vector<Line> lines;
    lines.reserve(lr.lines.size() + 1);
    for (size_t k = 0; k < lr.lines.size(); ++k) {
        Line l;
        l.no = static_cast<int>(k) + 1;
        l.raw = lr.lines[k];
        l.blank = l.raw.find_first_not_of(" \t\r\n") == std::string::npos;
        lines.push_back(l);
    }
    int depth = 0;
    for (const Tok& t : lr.toks) {
        if (t.line <= 0 || static_cast<size_t>(t.line) > lines.size()) continue;
        Line& l = lines[static_cast<size_t>(t.line - 1)];
        if (l.toks.empty()) l.depth = depth;
        l.toks.push_back(t);
        if (t.text == "{") ++depth;
        else if (t.text == "}") { if (depth > 0) --depth; }
    }
    return lines;
}

inline std::string lowerCopy(std::string s) {
    for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
    return s;
}

inline bool isComparisonOp(const std::string& t) {
    return t == "==" || t == "!=" || t == "<" || t == ">" || t == "<=" || t == ">=";
}

inline bool isAssignOp(const std::string& t) {
    return t == "=" || t == "+=" || t == "-=" || t == "*=" || t == "/=" || t == "%=";
}

inline bool numericLiteralIsZero(const std::string& t) {
    if (t.empty()) return false;
    size_t p = 0;
    while (p < t.size() && (t[p] == '0' || t[p] == '.')) ++p;
    return p == t.size() && t.find('.') != std::string::npos
               ? true
               : (t.size() == 1 && t[0] == '0');
}

inline bool looksLikeFloatLiteral(const std::string& t) {
    if (t.empty() || t[0] < '0' || t[0] > '9') return false;
    return t.find('.') != std::string::npos ||
           t.find('e') != std::string::npos ||
           t.find('E') != std::string::npos;
}

inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

inline std::string joinTokens(const std::vector<Tok>& toks, size_t from, size_t to) {
    std::string out;
    for (size_t i = from; i < to && i < toks.size(); ++i) {
        if (!out.empty()) out += " ";
        out += toks[i].text;
    }
    return out;
}

// ---------------------------------------------------------------------------
// Analysis context
// ---------------------------------------------------------------------------

struct Finding {
    std::string rule;
    std::string severity;
    std::string file;
    int line = 0;
    int col = 1;
    std::string message;
    std::string suggestion;
    std::string source;
};

struct Options {
    bool json = false;
    bool list_rules = false;
    bool explain = false;
    bool show_help = false;
    bool show_stats = false;
    bool quiet = false;
    bool verbose = false;
    bool fail_on_warning = false;
    bool fail_on_note = false;
    int max_line = 120;
    int max_nesting = 4;
    int max_function_lines = 120;
    int min_string_length = 16;
    int repeat_string_threshold = 3;
    int repeat_number_threshold = 5;
    std::string file;
    std::string explain_id;
    std::string config;
    std::set<std::string> enabled;
    std::set<std::string> disabled;
    std::string severity_floor = "note";
};

struct FunctionInfo {
    std::string name;
    int line = 0;
    int open_line = 0;
    int close_line = 0;
    std::string return_type;
    std::vector<std::string> params;
    int param_line = 0;
};

struct Context {
    std::string file;
    std::vector<Line> lines;
    std::vector<Tok> toks;
    std::vector<Finding> findings;
    std::vector<Comment> comments;
    Options opt;
    std::set<std::string> ignore_file;
    std::map<int, std::set<std::string>> ignore_by_line;
    std::map<int, std::set<std::string>> ignore_next_line;
    std::vector<FunctionInfo> functions;

    bool ruleActive(const std::string& id) const {
        const Rule* r = findRule(id);
        if (!r) return false;
        if (!opt.enabled.empty()) {
            if (opt.enabled.find(id) == opt.enabled.end()) return false;
        } else if (!r->enabled_by_default) {
            return false;
        }
        if (opt.disabled.find(id) != opt.disabled.end()) return false;
        return true;
    }

    static int severityRank(const std::string& s) {
        if (s == "error") return 3;
        if (s == "warning") return 2;
        if (s == "note") return 1;
        return 0;
    }

    bool severityAllowed(const std::string& sev) const {
        return severityRank(sev) >= severityRank(opt.severity_floor);
    }

    bool suppressed(int line, const std::string& id) const {
        if (ignore_file.find(id) != ignore_file.end()) return true;
        auto a = ignore_by_line.find(line);
        if (a != ignore_by_line.end()) {
            if (a->second.find("all") != a->second.end()) return true;
            if (a->second.find(id) != a->second.end()) return true;
        }
        auto b = ignore_next_line.find(line);
        if (b != ignore_next_line.end()) {
            if (b->second.find("all") != b->second.end()) return true;
            if (b->second.find(id) != b->second.end()) return true;
        }
        return false;
    }

    void add(const std::string& id, int line, int col, const std::string& message,
             const std::string& suggestion) {
        if (!ruleActive(id)) return;
        const Rule* r = findRule(id);
        if (!r) return;
        if (!severityAllowed(r->severity)) return;
        if (suppressed(line, id)) return;
        Finding f;
        f.rule = id;
        f.severity = r->severity;
        f.file = file;
        f.line = line > 0 ? line : 1;
        f.col = col > 0 ? col : 1;
        f.message = message;
        f.suggestion = suggestion.empty() ? r->suggestion : suggestion;
        if (line > 0 && static_cast<size_t>(line) <= lines.size())
            f.source = lines[static_cast<size_t>(line - 1)].raw;
        findings.push_back(f);
    }

    const Line* lineAt(int n) const {
        if (n <= 0 || static_cast<size_t>(n) > lines.size()) return nullptr;
        return &lines[static_cast<size_t>(n - 1)];
    }
};

// ---------------------------------------------------------------------------
// Shared helpers
// ---------------------------------------------------------------------------

// Parse the ids inside a suppression directive, e.g.
//   // mtg:ignore[W1001,W1003]   or   // mtg:ignore-file[W1016]
inline std::set<std::string> parseSuppressIds(const std::string& text) {
    std::set<std::string> ids;
    size_t l = text.find('[');
    size_t r = text.find(']', l == std::string::npos ? 0 : l);
    if (l == std::string::npos || r == std::string::npos || r <= l) return ids;
    std::string body = text.substr(l + 1, r - l - 1);
    size_t start = 0;
    while (start <= body.size()) {
        size_t comma = body.find(',', start);
        std::string part = comma == std::string::npos
                               ? body.substr(start)
                               : body.substr(start, comma - start);
        part = trim(part);
        for (char& ch : part) if (ch >= 'a' && ch <= 'z') ch = char(ch - 'a' + 'A');
        if (!part.empty()) ids.insert(part);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    if (ids.empty()) ids.insert("all");
    return ids;
}

inline void collectSuppressionsFrom(Context& ctx, const LexResult& lr) {
    for (const Comment& c : lr.comments) {
        std::string text = c.text;
        size_t at = text.find('@');
        std::string colPart;
        if (at != std::string::npos) {
            colPart = text.substr(at + 1);
            text = text.substr(0, at);
        }
        (void)colPart;  // column is not needed for suppression matching
        std::string low = lowerCopy(text);
        if (low.find("mtg:ignore-file") != std::string::npos) {
            std::set<std::string> ids = parseSuppressIds(text);
            ctx.ignore_file.insert(ids.begin(), ids.end());
            continue;
        }
        if (low.find("mtg:ignore-next-line") != std::string::npos ||
            low.find("mtg:ignore next line") != std::string::npos) {
            std::set<std::string> ids = parseSuppressIds(text);
            ctx.ignore_next_line[c.line + 1].insert(ids.begin(), ids.end());
            continue;
        }
        if (low.find("mtg:ignore") != std::string::npos) {
            std::set<std::string> ids = parseSuppressIds(text);
            ctx.ignore_by_line[c.line].insert(ids.begin(), ids.end());
        }
    }
}

// Locate function-like declarations.  The grammar used by MTG is
//   create.mod Module::name(type a, ...).ReturnType { ... }
// but the analyser only needs the brace structure and a few tokens, so this
// recogniser tolerates both `create.mod` and bare `mod` prefixes.
inline std::vector<FunctionInfo> findFunctions(const Context& ctx) {
    std::vector<FunctionInfo> out;
    const std::vector<Tok>& t = ctx.toks;
    for (size_t i = 0; i < t.size(); ++i) {
        bool isFn = false;
        if (t[i].kind == Tk::Ident && lowerCopy(t[i].text) == "mod") {
            // Skip the 'create .' prefix if present.
            size_t p = i;
            if (p >= 2 && lowerCopy(t[p - 1].text) == "." &&
                lowerCopy(t[p - 2].text) == "create") isFn = true;
            else if (p == 0 || t[p - 1].text != ".") isFn = true;
        }
        if (!isFn) continue;
        // Find the parameter list opening bracket.
        size_t open = i + 1;
        while (open < t.size() && t[open].text != "(" && t[open].text != "{" &&
               t[open].line <= t[i].line + 1) ++open;
        if (open >= t.size() || t[open].text != "(") continue;
        size_t close = open + 1;
        int nesting = 0;
        while (close < t.size()) {
            if (t[close].text == "(") ++nesting;
            else if (t[close].text == ")") {
                if (nesting == 0) break;
                --nesting;
            }
            ++close;
        }
        if (close >= t.size()) continue;
        // Look for the body brace, optionally preceded by '.ReturnType'.
        size_t brace = close + 1;
        std::string ret;
        while (brace < t.size() && t[brace].text != "{") {
            if (t[brace].text == "." && brace + 1 < t.size() &&
                t[brace + 1].kind == Tk::Ident) {
                ret = t[brace + 1].text;
                ++brace;
            }
            if (t[brace].line > t[close].line + 2) break;
            ++brace;
        }
        if (brace >= t.size() || t[brace].text != "{") continue;

        FunctionInfo f;
        f.line = t[i].line;
        f.open_line = t[brace].line;
        f.param_line = t[open].line;
        // Name is the identifier chain between `mod` and `(`.
        for (size_t k = i + 1; k < open; ++k) {
            if (t[k].kind == Tk::Ident) f.name = t[k].text;
        }
        // Return type: last dotted identifier after ')' that is not a call.
        for (size_t k = close + 1; k < brace; ++k) {
            if (t[k].text == "." && k + 1 < brace && t[k + 1].kind == Tk::Ident)
                ret = t[k + 1].text;
        }
        f.return_type = ret;
        // Parameters: identifiers followed by a comma or ')' inside the
        // parentheses, ignoring type names that precede them.
        for (size_t k = open + 1; k < close; ++k) {
            if (t[k].kind != Tk::Ident) continue;
            size_t nxt = k + 1;
            while (nxt < close && t[nxt].kind == Tk::Str) ++nxt;
            if (nxt < close && (t[nxt].text == "," || t[nxt].text == ")")) {
                f.params.push_back(t[k].text);
            }
        }
        // Match the closing brace.
        int depth = 0;
        size_t k = brace;
        for (; k < t.size(); ++k) {
            if (t[k].text == "{") ++depth;
            else if (t[k].text == "}") {
                --depth;
                if (depth == 0) break;
            }
        }
        f.close_line = k < t.size() ? t[k].line : f.open_line;
        out.push_back(f);
        i = k;
    }
    return out;
}

inline bool withinFunction(const FunctionInfo& f, int line) {
    return line >= f.open_line && line <= f.close_line;
}

// ---------------------------------------------------------------------------
// Declaration recognition shared by W1001 / W1002 / W1013
// ---------------------------------------------------------------------------

// Recognise `create.<type> name = ...;` and `create.<type> name;`.
// Returns an empty string when the line is not a local declaration.
inline std::string localDeclName(const Line& l, size_t& nameIndex) {
    nameIndex = 0;
    if (l.toks.size() < 4) return std::string();
    size_t create = 0;
    bool ok = false;
    for (size_t i = 0; i + 1 < l.toks.size(); ++i) {
        if (l.toks[i].kind == Tk::Ident && lowerCopy(l.toks[i].text) == "create" &&
            l.toks[i + 1].text == ".") {
            create = i;
            ok = true;
            break;
        }
    }
    if (!ok) return std::string();
    // The name is the last identifier immediately before the first top-level
    // '=' or ';' (or before '{' for a declaration without initialiser).
    int par = 0;
    for (size_t i = create + 2; i < l.toks.size(); ++i) {
        if (l.toks[i].text == "(") ++par;
        else if (l.toks[i].text == ")") { if (par > 0) --par; }
        else if (par == 0 && (l.toks[i].text == "=" || l.toks[i].text == ";" ||
                              l.toks[i].text == ",")) {
            if (i > create + 2 && l.toks[i - 1].kind == Tk::Ident) {
                nameIndex = i - 1;
                return l.toks[i - 1].text;
            }
            return std::string();
        }
    }
    return std::string();
}

inline std::string declaredType(const Line& l) {
    for (size_t i = 0; i + 2 < l.toks.size(); ++i) {
        if (l.toks[i].kind == Tk::Ident && lowerCopy(l.toks[i].text) == "create" &&
            l.toks[i + 1].text == "." && l.toks[i + 2].kind == Tk::Ident)
            return lowerCopy(l.toks[i + 2].text);
    }
    return std::string();
}

inline int countIdent(const std::vector<Tok>& toks, const std::string& name) {
    int n = 0;
    for (const Tok& t : toks)
        if (t.kind == Tk::Ident && t.text == name) ++n;
    return n;
}

// ---------------------------------------------------------------------------
// W1001 - unused local variable
// ---------------------------------------------------------------------------
inline void ruleUnusedLocals(Context& ctx) {
    for (const Line& l : ctx.lines) {
        if (l.depth < 1 || l.toks.empty()) continue;
        size_t idx = 0;
        const std::string name = localDeclName(l, idx);
        if (name.empty() || name == "_") continue;
        // A declaration that is consumed by a longer expression on the same
        // line is not a candidate; only plain `create.T n = ...;` is.
        if (countIdent(ctx.toks, name) > 1) continue;
        const Tok& t = l.toks[idx];
        ctx.add("W1001", t.line, t.col,
                "局部变量 '" + name + "' 声明后从未被读取",
                "删除声明，或把名字改成 _ 表示有意保留。");
    }
}

// ---------------------------------------------------------------------------
// W1002 - shadowed name
// ---------------------------------------------------------------------------
inline void ruleShadowing(Context& ctx) {
    std::map<int, std::set<std::string>> scopes;
    for (const Line& l : ctx.lines) {
        if (l.toks.empty()) continue;
        // Leaving a scope discards its bindings.
        std::vector<int> dead;
        for (auto& kv : scopes) if (kv.first > l.depth) dead.push_back(kv.first);
        for (int d : dead) scopes.erase(d);

        size_t idx = 0;
        const std::string name = localDeclName(l, idx);
        if (name.empty()) continue;
        bool shadowed = false;
        for (auto& kv : scopes) {
            if (kv.first <= l.depth && kv.second.find(name) != kv.second.end()) {
                shadowed = true;
                break;
            }
        }
        // Parameter shadowing is the most confusing variant and does not
        // depend on scope bookkeeping succeeding.
        if (!shadowed) {
            for (const FunctionInfo& f : ctx.functions) {
                if (!withinFunction(f, l.no)) continue;
                for (const std::string& p : f.params) {
                    if (p == name && l.no != f.param_line) { shadowed = true; break; }
                }
                if (shadowed) break;
            }
        }
        if (shadowed) {
            const Tok& t = l.toks[idx];
            ctx.add("W1002", t.line, t.col,
                    "名字 '" + name + "' 遮蔽了外层作用域中的同名绑定",
                    "改成更具体的名字，避免读者误判引用目标。");
        }
        scopes[l.depth].insert(name);
    }
}

// ---------------------------------------------------------------------------
// W1003 - unreachable code after a control-flow terminator
// ---------------------------------------------------------------------------
inline bool isFlowTerminator(const Tok& t) {
    return t.kind == Tk::Ident &&
           (t.text == "return" || t.text == "break" || t.text == "continue");
}

// True only when the line ends with a top-level terminator.  A terminator
// nested inside an inline `if (...) { return; }` does not make the following
// line unreachable, so those lines are deliberately excluded.
inline bool endsFlow(const Line& l) {
    if (l.toks.empty()) return false;
    for (const Tok& t : l.toks) {
        if (t.kind != Tk::Ident) continue;
        if (t.text == "if" || t.text == "while" || t.text == "for" ||
            t.text == "match" || t.text == "else") return false;
    }
    size_t p = l.toks.size();
    while (p > 0 && l.toks[p - 1].text == ";") --p;
    if (p == 0) return false;
    return isFlowTerminator(l.toks[p - 1]);
}

inline bool containsReturn(const Line& l) {
    for (const Tok& t : l.toks)
        if (t.kind == Tk::Ident && t.text == "return") return true;
    return false;
}

inline void ruleUnreachable(Context& ctx) {
    int pending = -1;
    for (const Line& l : ctx.lines) {
        if (l.toks.empty()) continue;
        if (pending >= 0) {
            if (l.depth < pending) { pending = -1; }
            else if (l.toks.front().text == "}") { pending = -1; }
            else if (l.depth == pending) {
                const Tok& t = l.toks.front();
                ctx.add("W1003", t.line, t.col,
                        "控制流终止语句之后的代码永远不会执行",
                        "删除这段语句，或改写条件让两条路径都有机会执行。");
            }
        }
        if (endsFlow(l)) pending = l.depth;
    }
}

// ---------------------------------------------------------------------------
// W1004 - division by a literal zero
// ---------------------------------------------------------------------------
inline void ruleDivByZero(Context& ctx) {
    for (size_t i = 0; i + 1 < ctx.toks.size(); ++i) {
        if (ctx.toks[i].text != "/" && ctx.toks[i].text != "%") continue;
        const Tok& rhs = ctx.toks[i + 1];
        if (rhs.kind != Tk::Number || !numericLiteralIsZero(rhs.text)) continue;
        ctx.add("W1004", rhs.line, rhs.col,
                std::string("'") + ctx.toks[i].text + "' 的分母是字面量 0",
                "检查分母拼写，或在运算前做非零保护。");
    }
}

// ---------------------------------------------------------------------------
// W1005 - self comparison
// ---------------------------------------------------------------------------
inline void ruleSelfCompare(Context& ctx) {
    for (size_t i = 0; i + 2 < ctx.toks.size(); ++i) {
        if (ctx.toks[i].kind != Tk::Ident) continue;
        if (!isComparisonOp(ctx.toks[i + 1].text)) continue;
        if (ctx.toks[i + 2].kind != Tk::Ident) continue;
        if (ctx.toks[i].text != ctx.toks[i + 2].text) continue;
        ctx.add("W1005", ctx.toks[i + 1].line, ctx.toks[i + 1].col,
                "'" + ctx.toks[i].text + "' 与自身比较，结果恒定",
                "确认比较的另一侧是否本应是另一个变量。");
    }
}

// ---------------------------------------------------------------------------
// W1006 - empty block
// ---------------------------------------------------------------------------
inline void ruleEmptyBlock(Context& ctx) {
    for (size_t i = 0; i + 1 < ctx.toks.size(); ++i) {
        if (ctx.toks[i].text != "{" || ctx.toks[i + 1].text != "}") continue;
        // A default/empty case label is a legitimate idiom; skip when the
        // opening brace is immediately preceded by an else or a case label.
        if (i > 0 && (ctx.toks[i - 1].text == "else" ||
                      ctx.toks[i - 1].text == ":")) continue;
        ctx.add("W1006", ctx.toks[i].line, ctx.toks[i].col,
                "空代码块没有语句",
                "补上实现，或写注释说明这是刻意的空操作。");
    }
}

// ---------------------------------------------------------------------------
// W1007 - duplicated condition in an if / else-if chain
// ---------------------------------------------------------------------------
inline std::string conditionText(const Line& l) {
    for (size_t i = 0; i < l.toks.size(); ++i) {
        if (l.toks[i].kind != Tk::Ident || lowerCopy(l.toks[i].text) != "if") continue;
        size_t p = i + 1;
        while (p < l.toks.size() && l.toks[p].text != "(") ++p;
        if (p >= l.toks.size()) return std::string();
        int depth = 0;
        size_t e = p;
        for (; e < l.toks.size(); ++e) {
            if (l.toks[e].text == "(") ++depth;
            else if (l.toks[e].text == ")") {
                --depth;
                if (depth == 0) break;
            }
        }
        if (e >= l.toks.size()) return std::string();
        return joinTokens(l.toks, p, e + 1);
    }
    return std::string();
}

inline void ruleDuplicateConditions(Context& ctx) {
    std::vector<std::pair<std::string, int>> seen;
    for (const Line& l : ctx.lines) {
        std::string cond = conditionText(l);
        if (cond.empty()) continue;
        for (size_t k = seen.size(); k > 0 && seen[k - 1].second >= l.no - 8; --k) {
            if (seen[k - 1].first == cond) {
                ctx.add("W1007", l.toks.front().line, l.toks.front().col,
                        "条件 " + cond + " 在附近的分支中重复出现",
                        "检查两个分支是否本应比较不同的变量。");
                break;
            }
        }
        seen.push_back(std::make_pair(cond, l.no));
    }
}

// ---------------------------------------------------------------------------
// W1008 - redundant else after return
// ---------------------------------------------------------------------------
inline void ruleRedundantElse(Context& ctx) {
    for (size_t i = 0; i < ctx.lines.size(); ++i) {
        const Line& l = ctx.lines[i];
        bool hasElse = false;
        for (const Tok& t : l.toks)
            if (t.kind == Tk::Ident && t.text == "else") hasElse = true;
        if (!hasElse || i == 0) continue;
        size_t p = i - 1;
        while (p > 0 && ctx.lines[p].toks.empty()) --p;
        const Line& prev = ctx.lines[p];
        if (prev.toks.empty() || prev.toks.front().text != "}") continue;
        if (!containsReturn(prev)) continue;
        ctx.add("W1008", l.toks.front().line, l.toks.front().col,
                "if 分支已经 return，后面的 else 只是多余的缩进",
                "去掉 else，把语句上移一层。");
    }
}

// ---------------------------------------------------------------------------
// W1009 - assignment inside a condition
// ---------------------------------------------------------------------------
inline void ruleAssignInCondition(Context& ctx) {
    for (size_t i = 0; i < ctx.toks.size(); ++i) {
        const Tok& t = ctx.toks[i];
        if (t.kind != Tk::Ident) continue;
        if (t.text != "if" && t.text != "while" && t.text != "unless") continue;
        size_t p = i + 1;
        while (p < ctx.toks.size() && ctx.toks[p].text != "(" &&
               ctx.toks[p].line <= t.line) ++p;
        if (p >= ctx.toks.size()) continue;
        int depth = 0;
        size_t e = p;
        for (; e < ctx.toks.size(); ++e) {
            if (ctx.toks[e].text == "(") ++depth;
            else if (ctx.toks[e].text == ")") {
                --depth;
                if (depth == 0) break;
            }
        }
        for (size_t k = p + 1; k < e && k < ctx.toks.size(); ++k) {
            if (ctx.toks[k].text != "=") continue;
            if (k > p && isComparisonOp(ctx.toks[k - 1].text)) continue;
            if (k + 1 < e && isComparisonOp(ctx.toks[k + 1].text)) continue;
            ctx.add("W1009", ctx.toks[k].line, ctx.toks[k].col,
                    "条件表达式里出现单个 '='，可能本意是 '=='",
                    "若是比较改为 ==；若确实要赋值，请拆成独立语句。");
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// W1010 - self assignment
// ---------------------------------------------------------------------------
inline void ruleSelfAssign(Context& ctx) {
    for (size_t i = 1; i + 2 < ctx.toks.size(); ++i) {
        if (ctx.toks[i].kind != Tk::Ident || ctx.toks[i].text != "=") continue;
        if (ctx.toks[i - 1].kind != Tk::Ident) continue;
        if (ctx.toks[i + 1].kind != Tk::Ident) continue;
        if (ctx.toks[i + 2].text != ";") continue;
        if (ctx.toks[i - 1].text != ctx.toks[i + 1].text) continue;
        ctx.add("W1010", ctx.toks[i].line, ctx.toks[i].col,
                "'" + ctx.toks[i - 1].text + "' 被赋值为自身",
                "确认右侧是否本应是另一个表达式。");
    }
}

// ---------------------------------------------------------------------------
// W1011 - unused parameters
// ---------------------------------------------------------------------------
inline void ruleUnusedParameters(Context& ctx) {
    for (const FunctionInfo& f : ctx.functions) {
        if (f.params.empty()) continue;
        for (const std::string& p : f.params) {
            if (p.empty() || p[0] == '_') continue;
            int uses = 0;
            for (const Tok& t : ctx.toks) {
                if (t.kind != Tk::Ident || t.text != p) continue;
                if (t.line == f.param_line && t.line <= f.open_line) continue;
                ++uses;
            }
            if (uses == 0) {
                ctx.add("W1011", f.line, 1,
                        "函数 " + f.name + " 的参数 '" + p + "' 从未被读取",
                        "删除该参数，或改名为 _" + p + " 表示有意不用。");
            }
        }
    }
}

// ---------------------------------------------------------------------------
// W1012 - function with a return type but no return statement
// ---------------------------------------------------------------------------
inline void ruleMissingReturn(Context& ctx) {
    for (const FunctionInfo& f : ctx.functions) {
        if (f.return_type.empty()) continue;
        std::string rt = lowerCopy(f.return_type);
        if (rt == "void" || rt == "unit" || rt == "空") continue;
        bool hasReturn = false;
        for (const Tok& t : ctx.toks) {
            if (t.line < f.open_line || t.line > f.close_line) continue;
            if (t.kind == Tk::Ident && t.text == "return") { hasReturn = true; break; }
        }
        if (!hasReturn) {
            ctx.add("W1012", f.line, 1,
                    "函数 " + f.name + " 声明返回 " + f.return_type +
                        "，但函数体没有 return",
                    "为每条控制流路径补上返回值。");
        }
    }
}

// ---------------------------------------------------------------------------
// W1013 - exact comparison of floating point values
// ---------------------------------------------------------------------------
inline void ruleFloatEquality(Context& ctx) {
    std::set<std::string> floatNames;
    for (const Line& l : ctx.lines) {
        std::string ty = declaredType(l);
        if (ty != "double" && ty != "float" && ty != "real") continue;
        size_t idx = 0;
        std::string name = localDeclName(l, idx);
        if (!name.empty()) floatNames.insert(name);
    }
    for (size_t i = 0; i + 1 < ctx.toks.size(); ++i) {
        const Tok& op = ctx.toks[i];
        if (op.text != "==" && op.text != "!=") continue;
        bool left = i > 0 && (ctx.toks[i - 1].kind == Tk::Number &&
                              looksLikeFloatLiteral(ctx.toks[i - 1].text) ||
                              ctx.toks[i - 1].kind == Tk::Ident &&
                                  floatNames.find(ctx.toks[i - 1].text) != floatNames.end());
        bool right = i + 1 < ctx.toks.size() &&
                     (ctx.toks[i + 1].kind == Tk::Number &&
                          looksLikeFloatLiteral(ctx.toks[i + 1].text) ||
                      ctx.toks[i + 1].kind == Tk::Ident &&
                          floatNames.find(ctx.toks[i + 1].text) != floatNames.end());
        if (!left && !right) continue;
        ctx.add("W1013", op.line, op.col,
                "浮点数直接用 '" + op.text + "' 比较可能受舍入误差影响",
                "改为比较差值绝对值是否小于一个明确的 epsilon。");
    }
}

// ---------------------------------------------------------------------------
// W1014 - repeated long string literal
// ---------------------------------------------------------------------------
inline void ruleRepeatedStrings(Context& ctx) {
    std::map<std::string, std::vector<Tok>> occurrences;
    for (const Tok& t : ctx.toks) {
        if (t.kind != Tk::Str) continue;
        if (static_cast<int>(t.text.size()) < ctx.opt.min_string_length) continue;
        occurrences[t.text].push_back(t);
    }
    for (const auto& kv : occurrences) {
        if (static_cast<int>(kv.second.size()) < ctx.opt.repeat_string_threshold) continue;
        const Tok& first = kv.second.front();
        std::string shown = kv.first.size() > 24 ? kv.first.substr(0, 24) + "..." : kv.first;
        ctx.add("W1014", first.line, first.col,
                "长字符串 " + shown + " 出现 " + std::to_string(kv.second.size()) + " 次",
                "提取为具名常量，避免日后漏改。");
    }
}

// ---------------------------------------------------------------------------
// W1015 - TODO / FIXME markers in comments
// ---------------------------------------------------------------------------
inline void ruleTodoMarkers(Context& ctx) {
    for (const Comment& c : ctx.comments) {
        std::string low = lowerCopy(c.text);
        size_t p = low.find("todo");
        if (p == std::string::npos) p = low.find("fixme");
        if (p == std::string::npos) p = low.find("xxx");
        if (p == std::string::npos) continue;
        ctx.add("W1015", c.line, 1,
                "注释里遗留了未跟踪的 TODO/FIXME 标记",
                "转成带编号的任务，或补完实现后删除。");
    }
}

// ---------------------------------------------------------------------------
// W1016 - long lines
// ---------------------------------------------------------------------------
inline void ruleLongLines(Context& ctx) {
    for (const Line& l : ctx.lines) {
        if (static_cast<int>(l.raw.size()) <= ctx.opt.max_line) continue;
        ctx.add("W1016", l.no, ctx.opt.max_line + 1,
                "本行 " + std::to_string(l.raw.size()) + " 字节，超过限制 " +
                    std::to_string(ctx.opt.max_line),
                "在运算符或参数边界换行。");
    }
}

// ---------------------------------------------------------------------------
// W1017 - trailing whitespace
// ---------------------------------------------------------------------------
inline void ruleTrailingWhitespace(Context& ctx) {
    for (const Line& l : ctx.lines) {
        if (l.raw.empty()) continue;
        char last = l.raw[l.raw.size() - 1];
        if (last != ' ' && last != '\t' && last != '\r') continue;
        int col = static_cast<int>(l.raw.size());
        ctx.add("W1017", l.no, col,
                "行尾存在空白字符",
                "删除行尾空白；mtg fmt 可自动处理。");
    }
}

// ---------------------------------------------------------------------------
// W1018 - deeply nested control flow
// ---------------------------------------------------------------------------
inline void ruleDeepNesting(Context& ctx) {
    for (const Line& l : ctx.lines) {
        if (l.toks.empty() || l.depth <= ctx.opt.max_nesting) continue;
        ctx.add("W1018", l.no, l.toks.front().col,
                "缩进层级 " + std::to_string(l.depth) + " 超过限制 " +
                    std::to_string(ctx.opt.max_nesting),
                "用早返回、辅助函数或表驱动逻辑压平层级。");
    }
}

// ---------------------------------------------------------------------------
// W1019 - long function body
// ---------------------------------------------------------------------------
inline void ruleLongFunctions(Context& ctx) {
    for (const FunctionInfo& f : ctx.functions) {
        int span = f.close_line - f.open_line;
        if (span <= ctx.opt.max_function_lines) continue;
        ctx.add("W1019", f.line, 1,
                "函数 " + f.name + " 的函数体有 " + std::to_string(span) + " 行",
                "按职责拆成若干小函数。");
    }
}

// ---------------------------------------------------------------------------
// W1020 - duplicate import
// ---------------------------------------------------------------------------
inline void ruleDuplicateImports(Context& ctx) {
    std::map<std::string, int> seen;
    for (const Line& l : ctx.lines) {
        bool isImport = false;
        for (const Tok& t : l.toks)
            if (t.kind == Tk::Ident && lowerCopy(t.text) == "import") isImport = true;
        if (!isImport) continue;
        std::string key;
        for (const Tok& t : l.toks) key += t.text;
        auto it = seen.find(key);
        if (it != seen.end()) {
            ctx.add("W1020", l.no, l.toks.front().col,
                    "模块 " + key + " 在第 " + std::to_string(it->second) + " 行已经导入",
                    "删除重复的 import。");
        } else {
            seen[key] = l.no;
        }
    }
}

// ---------------------------------------------------------------------------
// W1021 - stray empty statement
// ---------------------------------------------------------------------------
inline void ruleEmptyStatements(Context& ctx) {
    for (size_t i = 1; i + 1 < ctx.toks.size(); ++i) {
        if (ctx.toks[i].text != ";") continue;
        if (ctx.toks[i - 1].text != ";" && ctx.toks[i - 1].text != "{" &&
            ctx.toks[i - 1].text != "}") continue;
        ctx.add("W1021", ctx.toks[i].line, ctx.toks[i].col,
                "孤立的空语句 ';'",
                "删除多余分号，并确认循环体或条件体确实存在。");
    }
}

// ---------------------------------------------------------------------------
// W1022 - condition followed by an empty statement
// ---------------------------------------------------------------------------
inline void ruleEmptyConditionBody(Context& ctx) {
    for (size_t i = 0; i + 1 < ctx.toks.size(); ++i) {
        const Tok& t = ctx.toks[i];
        if (t.kind != Tk::Ident || (t.text != "if" && t.text != "while")) continue;
        size_t p = i + 1;
        while (p < ctx.toks.size() && ctx.toks[p].text != ")" &&
               ctx.toks[p].line <= t.line) ++p;
        if (p >= ctx.toks.size() || ctx.toks[p].text != ")") continue;
        if (p + 1 >= ctx.toks.size() || ctx.toks[p + 1].text != ";") continue;
        ctx.add("W1022", ctx.toks[p + 1].line, ctx.toks[p + 1].col,
                std::string(t.text) + " 的条件体是空语句，条件判断不起作用",
                "删除分号或补上真正的语句体。");
    }
}

// ---------------------------------------------------------------------------
// W1023 - chained comparison
// ---------------------------------------------------------------------------
inline void ruleChainedComparison(Context& ctx) {
    for (size_t i = 0; i + 4 < ctx.toks.size(); ++i) {
        if (!isComparisonOp(ctx.toks[i + 1].text)) continue;
        if (!isComparisonOp(ctx.toks[i + 3].text)) continue;
        if (ctx.toks[i].kind != Tk::Ident || ctx.toks[i + 2].kind != Tk::Ident) continue;
        if (ctx.toks[i + 4].kind != Tk::Ident && ctx.toks[i + 4].kind != Tk::Number) continue;
        ctx.add("W1023", ctx.toks[i + 1].line, ctx.toks[i + 1].col,
                "链式比较 " + ctx.toks[i].text + " " + ctx.toks[i + 1].text + " " +
                    ctx.toks[i + 2].text + " " + ctx.toks[i + 3].text +
                    " 的语义与数学写法不同",
                "拆成两个比较并用 && 连接。");
    }
}

// ---------------------------------------------------------------------------
// W1024 - mixed indentation styles
// ---------------------------------------------------------------------------
inline void ruleMixedIndentation(Context& ctx) {
    bool sawTab = false;
    bool sawSpaces = false;
    int firstTabLine = 0;
    int firstSpaceLine = 0;
    for (const Line& l : ctx.lines) {
        if (l.raw.empty()) continue;
        size_t p = 0;
        while (p < l.raw.size() && (l.raw[p] == ' ' || l.raw[p] == '\t')) ++p;
        if (p == 0) continue;
        std::string indent = l.raw.substr(0, p);
        if (indent.find('\t') != std::string::npos) {
            sawTab = true;
            if (!firstTabLine) firstTabLine = l.no;
        } else {
            sawSpaces = true;
            if (!firstSpaceLine) firstSpaceLine = l.no;
        }
    }
    if (sawTab && sawSpaces) {
        int line = firstTabLine;
        ctx.add("W1024", line, 1,
                "同一文件混用 Tab 与空格缩进（第 " + std::to_string(firstTabLine) +
                    " 行与第 " + std::to_string(firstSpaceLine) + " 行）",
                "统一使用空格；mtg fmt 可自动处理。");
    }
}

// ---------------------------------------------------------------------------
// W1025 - repeated magic numbers
// ---------------------------------------------------------------------------
inline void ruleMagicNumbers(Context& ctx) {
    std::map<std::string, std::vector<Tok>> seen;
    for (const Tok& t : ctx.toks) {
        if (t.kind != Tk::Number) continue;
        if (t.text == "0" || t.text == "1" || t.text == "2") continue;
        if (t.text.find('.') != std::string::npos) continue;
        seen[t.text].push_back(t);
    }
    for (const auto& kv : seen) {
        if (static_cast<int>(kv.second.size()) < ctx.opt.repeat_number_threshold) continue;
        const Tok& first = kv.second.front();
        ctx.add("W1025", first.line, first.col,
                "数字 " + kv.first + " 未命名地出现 " +
                    std::to_string(kv.second.size()) + " 次",
                "提取为具名常量，并在名字中写清业务含义。");
    }
}

// ---------------------------------------------------------------------------
// Engine: run all rules against a source buffer
// ---------------------------------------------------------------------------
inline Context analyse(const std::string& src, const std::string& file, const Options& opt) {
    LexResult lr = lexSource(src);
    Context ctx;
    ctx.file = file;
    ctx.lines = buildLines(lr);
    ctx.toks = lr.toks;
    ctx.comments = lr.comments;
    ctx.opt = opt;
    collectSuppressionsFrom(ctx, lr);
    ctx.functions = findFunctions(ctx);

    ruleUnusedLocals(ctx);
    ruleShadowing(ctx);
    ruleUnreachable(ctx);
    ruleDivByZero(ctx);
    ruleSelfCompare(ctx);
    ruleEmptyBlock(ctx);
    ruleDuplicateConditions(ctx);
    ruleRedundantElse(ctx);
    ruleAssignInCondition(ctx);
    ruleSelfAssign(ctx);
    ruleUnusedParameters(ctx);
    ruleMissingReturn(ctx);
    ruleFloatEquality(ctx);
    ruleRepeatedStrings(ctx);
    ruleTodoMarkers(ctx);
    ruleLongLines(ctx);
    ruleTrailingWhitespace(ctx);
    ruleDeepNesting(ctx);
    ruleLongFunctions(ctx);
    ruleDuplicateImports(ctx);
    ruleEmptyStatements(ctx);
    ruleEmptyConditionBody(ctx);
    ruleChainedComparison(ctx);
    ruleMixedIndentation(ctx);
    ruleMagicNumbers(ctx);

    std::stable_sort(ctx.findings.begin(), ctx.findings.end(),
                     [](const Finding& a, const Finding& b) {
                         if (a.line != b.line) return a.line < b.line;
                         if (a.col != b.col) return a.col < b.col;
                         return a.rule < b.rule;
                     });
    return ctx;
}

// ---------------------------------------------------------------------------
// Output helpers
// ---------------------------------------------------------------------------

inline std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    static const char* hex = "0123456789abcdef";
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out += hex[(c >> 4) & 0xF];
                    out += hex[c & 0xF];
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

inline int countSeverity(const std::vector<Finding>& fs, const std::string& sev) {
    int n = 0;
    for (const Finding& f : fs) if (f.severity == sev) ++n;
    return n;
}

inline std::string lintJson(const Context& ctx) {
    std::ostringstream o;
    o << "{\n";
    o << "  \"tool\": \"mtg-lint\",\n";
    o << "  \"version\": 1,\n";
    o << "  \"file\": \"" << jsonEscape(ctx.file) << "\",\n";
    o << "  \"summary\": {\n";
    o << "    \"total\": " << ctx.findings.size() << ",\n";
    o << "    \"errors\": " << countSeverity(ctx.findings, "error") << ",\n";
    o << "    \"warnings\": " << countSeverity(ctx.findings, "warning") << ",\n";
    o << "    \"notes\": " << countSeverity(ctx.findings, "note") << "\n";
    o << "  },\n";
    o << "  \"findings\": [";
    for (size_t i = 0; i < ctx.findings.size(); ++i) {
        const Finding& f = ctx.findings[i];
        o << (i ? ",\n" : "\n");
        o << "    {\"rule\": \"" << jsonEscape(f.rule) << "\", ";
        o << "\"severity\": \"" << jsonEscape(f.severity) << "\", ";
        o << "\"line\": " << f.line << ", ";
        o << "\"col\": " << f.col << ", ";
        o << "\"message\": \"" << jsonEscape(f.message) << "\", ";
        o << "\"suggestion\": \"" << jsonEscape(f.suggestion) << "\", ";
        o << "\"source\": \"" << jsonEscape(f.source) << "\"}";
    }
    o << (ctx.findings.empty() ? "" : "\n  ") << "]\n";
    o << "}\n";
    return o.str();
}

inline void printFindings(const Context& ctx) {
    for (const Finding& f : ctx.findings) {
        std::printf("[LINT] %s:%d:%d: %s %s: %s\n",
                    f.file.c_str(), f.line, f.col,
                    f.severity.c_str(), f.rule.c_str(), f.message.c_str());
        if (!ctx.opt.quiet) {
            if (!f.source.empty()) {
                std::printf("    %s\n", f.source.c_str());
                int prefix = f.col - 1;
                if (prefix < 0) prefix = 0;
                std::printf("    ");
                for (int i = 0; i < prefix; ++i) std::putchar(' ');
                std::printf("^\n");
            }
            if (!f.suggestion.empty())
                std::printf("    建议: %s\n", f.suggestion.c_str());
        }
    }
    const int errors = countSeverity(ctx.findings, "error");
    const int warnings = countSeverity(ctx.findings, "warning");
    const int notes = countSeverity(ctx.findings, "note");
    std::printf("[LINT] %s: %zu 项 (错误 %d / 警告 %d / 提示 %d)\n",
                ctx.file.c_str(), ctx.findings.size(), errors, warnings, notes);
}

inline void printStats(const Context& ctx) {
    std::map<std::string, int> counts;
    for (const Finding& f : ctx.findings) counts[f.rule]++;
    std::printf("%-8s %-6s %-34s %s\n", "规则", "次数", "标题", "严重级");
    for (const auto& kv : counts) {
        const Rule* r = findRule(kv.first);
        std::printf("%-8s %-6d %-34s %s\n",
                    kv.first.c_str(), kv.second,
                    r ? r->title : "?", r ? r->severity : "?");
    }
    if (counts.empty()) std::printf("（没有发现问题）\n");
}

inline void printRuleList(bool verbose) {
    std::printf("%-8s %-9s %-40s %s\n", "规则", "级别", "标题", "默认");
    for (const Rule& r : ruleCatalogue()) {
        std::printf("%-8s %-9s %-40s %s\n",
                    r.id, r.severity, r.title, r.enabled_by_default ? "开启" : "关闭");
        if (verbose) {
            std::printf("    为什么: %s\n", r.rationale);
            std::printf("    怎么修: %s\n", r.suggestion);
        }
    }
}

inline void printRuleExplain(const std::string& id) {
    const Rule* r = findRule(id);
    if (!r) {
        std::fprintf(stderr, "[LINT] 未知规则 '%s'；用 mtg lint --list 查看全部规则。\n",
                     id.c_str());
        return;
    }
    std::printf("规则: %s\n", r->id);
    std::printf("标题: %s\n", r->title);
    std::printf("级别: %s\n", r->severity);
    std::printf("为什么: %s\n", r->rationale);
    std::printf("怎么修: %s\n", r->suggestion);
    std::printf("抑制: // mtg:ignore[%s] 写在问题行，或使用 mtg:ignore-next-line[%s]。\n",
                r->id, r->id);
}

inline void printLintHelp() {
    std::printf("用法: mtg lint <文件.wei> [选项]\n\n");
    std::printf("  只读源码静态分析：不编译、不写回源文件、不生成可执行文件。\n\n");
    std::printf("选项:\n");
    std::printf("  --json                  输出机器可读 JSON（供 IDE / CI 消费）\n");
    std::printf("  --stats                 按规则汇总发现次数\n");
    std::printf("  --quiet                 只输出定位行，不打印源码与建议\n");
    std::printf("  --list [--verbose]      列出规则目录；--verbose 附带原因与修法\n");
    std::printf("  --explain <ID>          查看单条规则说明（也支持 --explain=ID）\n");
    std::printf("  --enable=ID,ID          只启用列出的规则（可多次给出）\n");
    std::printf("  --disable=ID,ID         关闭列出的规则（优先级高于 --enable）\n");
    std::printf("  --severity=note|warning|error  只报告不低于该级别的发现\n");
    std::printf("  --max-line=N            行长上限，默认 120\n");
    std::printf("  --max-nesting=N         嵌套上限，默认 4\n");
    std::printf("  --max-function-lines=N  函数体行数上限，默认 120\n");
    std::printf("  --fail-on-warning       出现警告也返回非 0\n");
    std::printf("  --fail-on-note          出现提示也返回非 0\n");
    std::printf("  --config=<文件>         显式读取配置；默认查找源码旁的 .mtglint\n");
    std::printf("  --self-test             自检规则目录与分析引擎\n");
    std::printf("  --help                  显示本帮助\n\n");
    std::printf("退出码: 0 未发现错误 / 1 有错误（或命中 fail-on 阈值） / 2 用法或 IO 错误\n\n");
    std::printf("源码内抑制:\n");
    std::printf("  // mtg:ignore[W1001]          抑制本行\n");
    std::printf("  // mtg:ignore-next-line[W1004] 抑制下一行\n");
    std::printf("  // mtg:ignore-file[W1016]     抑制整个文件\n\n");
    std::printf("配置示例 (.mtglint):\n");
    std::printf("  disable = W1016, W1024\n");
    std::printf("  max-line = 100\n");
    std::printf("  severity = warning\n\n");
    std::printf("示例:\n");
    std::printf("  mtg lint main.wei\n");
    std::printf("  mtg lint main.wei --json --severity=warning\n");
    std::printf("  mtg lint main.wei --enable=W1004,W1005 --fail-on-warning\n");
    std::printf("  mtg lint --explain W1012\n");
}

// ---------------------------------------------------------------------------
// Configuration file
// ---------------------------------------------------------------------------

inline std::string configPathFor(const std::string& file) {
    size_t slash = file.find_last_of("/\\");
    if (slash == std::string::npos) return ".mtglint";
    return file.substr(0, slash + 1) + ".mtglint";
}

inline bool parsePositiveInt(const std::string& s, int& out) {
    if (s.empty()) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    long long v = 0;
    for (char c : s) {
        v = v * 10 + (c - '0');
        if (v > 1000000) return false;
    }
    out = static_cast<int>(v);
    return true;
}

inline void addIds(std::set<std::string>& dest, const std::string& text) {
    size_t start = 0;
    while (start <= text.size()) {
        size_t comma = text.find(',', start);
        std::string id = comma == std::string::npos
                             ? text.substr(start)
                             : text.substr(start, comma - start);
        id = trim(id);
        for (char& ch : id) if (ch >= 'a' && ch <= 'z') ch = char(ch - 'a' + 'A');
        if (!id.empty()) dest.insert(id);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
}

inline bool applyConfigLine(Options& opt, const std::string& raw) {
    std::string line = trim(raw);
    if (line.empty() || line[0] == '#' || line[0] == ';') return true;
    size_t eq = line.find('=');
    if (eq == std::string::npos) return false;
    std::string key = trim(line.substr(0, eq));
    std::string val = trim(line.substr(eq + 1));
    for (char& ch : key) if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
    if (key == "enable") addIds(opt.enabled, val);
    else if (key == "disable") addIds(opt.disabled, val);
    else if (key == "max-line" || key == "max_line") {
        int n = 0; if (!parsePositiveInt(val, n)) return false; opt.max_line = n;
    } else if (key == "max-nesting" || key == "max_nesting") {
        int n = 0; if (!parsePositiveInt(val, n)) return false; opt.max_nesting = n;
    } else if (key == "max-function-lines" || key == "max_function_lines") {
        int n = 0; if (!parsePositiveInt(val, n)) return false; opt.max_function_lines = n;
    } else if (key == "severity" || key == "severity-floor") {
        std::string v = lowerCopy(val);
        if (v != "note" && v != "warning" && v != "error") return false;
        opt.severity_floor = v;
    } else if (key == "fail-on-warning") {
        opt.fail_on_warning = val == "true" || val == "1" || val == "yes";
    } else if (key == "fail-on-note") {
        opt.fail_on_note = val == "true" || val == "1" || val == "yes";
    } else {
        return false;
    }
    return true;
}

inline bool loadConfig(Options& opt, const std::string& path, std::string& err) {
    std::ifstream in(path.c_str());
    if (!in) {
        err = "无法读取配置文件 " + path;
        return false;
    }
    std::string line;
    int no = 0;
    while (std::getline(in, line)) {
        ++no;
        if (!applyConfigLine(opt, line)) {
            err = path + ":" + std::to_string(no) + ": 无法识别的配置项 '" + trim(line) + "'";
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// CLI parsing
// ---------------------------------------------------------------------------

inline int editDistance(const std::string& a, const std::string& b) {
    const size_t n = a.size(), m = b.size();
    std::vector<int> prev(m + 1, 0), cur(m + 1, 0);
    for (size_t j = 0; j <= m; ++j) prev[j] = static_cast<int>(j);
    for (size_t i = 1; i <= n; ++i) {
        cur[0] = static_cast<int>(i);
        for (size_t j = 1; j <= m; ++j) {
            int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            int del = prev[j] + 1;
            int ins = cur[j - 1] + 1;
            int sub = prev[j - 1] + cost;
            cur[j] = std::min(del, std::min(ins, sub));
        }
        prev.swap(cur);
    }
    return prev[m];
}

inline std::string suggestOption(const std::string& bad) {
    static const std::vector<std::string> known = {
        "--json", "--stats", "--quiet", "--list", "--explain", "--enable",
        "--disable", "--severity", "--max-line", "--max-nesting",
        "--max-function-lines", "--fail-on-warning", "--fail-on-note",
        "--config", "--self-test", "--help", "--verbose"
    };
    std::string best;
    int bestD = 1000;
    for (const std::string& k : known) {
        int d = editDistance(lowerCopy(bad), lowerCopy(k));
        if (d < bestD) { bestD = d; best = k; }
    }
    if (bestD <= 3) return "，你是不是想写 " + best;
    return std::string();
}

inline bool knownOption(const std::string& arg) {
    static const std::set<std::string> exact = {
        "--json", "--stats", "--quiet", "--list", "--list-rules", "--verbose",
        "--fail-on-warning", "--fail-on-note", "--self-test", "--help",
        "-h", "help", "-no-color", "--no-color"
    };
    if (exact.find(arg) != exact.end()) return true;
    static const std::vector<std::string> prefixes = {
        "--explain", "--enable", "--disable", "--severity", "--max-line",
        "--max-nesting", "--max-function-lines", "--min-string-length",
        "--repeat-string-threshold", "--repeat-number-threshold", "--config"
    };
    for (const std::string& p : prefixes) {
        if (arg == p || arg.rfind(p + "=", 0) == 0) return true;
    }
    return false;
}

// Only the `--name=value` form is handled here.  The `--name value` form is
// implemented by the caller because it needs to advance the argument index.
inline bool takeValue(const std::string& arg, const std::string& name,
                      std::string& value) {
    if (arg.rfind(name + "=", 0) != 0) return false;
    value = arg.substr(name.size() + 1);
    return !value.empty();
}

inline bool parseLintArgs(int argc, char** argv, Options& opt, std::string& err) {
    bool sawFile = false;
    bool wantList = false;
    bool wantSelfTest = false;
    bool verbose = false;
    for (int i = 2; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h" || arg == "help") {
            opt.show_help = true;
            return true;
        }
        if (!arg.empty() && arg[0] == '-' && !knownOption(arg)) {
            err = "未知选项 '" + arg + "'" + suggestOption(arg);
            return false;
        }
        if (!sawFile && (arg.empty() || arg[0] != '-')) {
            opt.file = arg;
            sawFile = true;
            continue;
        }
        if (arg == "--json") { opt.json = true; continue; }
        if (arg == "--stats") { opt.show_stats = true; continue; }
        if (arg == "--quiet") { opt.quiet = true; continue; }
        if (arg == "--verbose") { verbose = true; continue; }
        if (arg == "--list" || arg == "--list-rules") { wantList = true; continue; }
        if (arg == "--fail-on-warning") { opt.fail_on_warning = true; continue; }
        if (arg == "--fail-on-note") { opt.fail_on_note = true; continue; }
        if (arg == "--self-test") { wantSelfTest = true; continue; }
        if (arg == "-no-color" || arg == "--no-color") continue;
        if (arg == "--explain") {
            if (i + 1 >= argc || std::string(argv[i + 1]).empty()) {
                err = "--explain 缺少规则 ID";
                return false;
            }
            opt.explain = true;
            opt.explain_id = argv[++i];
            continue;
        }
        std::string value;
        if (takeValue(arg, "--explain", value)) {
            opt.explain = true; opt.explain_id = value; continue;
        }
        if (takeValue(arg, "--enable", value)) {
            addIds(opt.enabled, value); continue;
        }
        if (takeValue(arg, "--disable", value)) {
            addIds(opt.disabled, value); continue;
        }
        if (takeValue(arg, "--severity", value)) {
            std::string v = lowerCopy(value);
            if (v != "note" && v != "warning" && v != "error") {
                err = "未知的 --severity 值 '" + value +
                      "'（可选: note / warning / error）";
                return false;
            }
            opt.severity_floor = v;
            continue;
        }
        if (takeValue(arg, "--config", value)) {
            opt.config = value;
            continue;
        }
        int* intTarget = nullptr;
        std::string name;
        if (arg.rfind("--max-line=", 0) == 0) { intTarget = &opt.max_line; name = "--max-line"; }
        else if (arg.rfind("--max-nesting=", 0) == 0) { intTarget = &opt.max_nesting; name = "--max-nesting"; }
        else if (arg.rfind("--max-function-lines=", 0) == 0) { intTarget = &opt.max_function_lines; name = "--max-function-lines"; }
        else if (arg.rfind("--min-string-length=", 0) == 0) { intTarget = &opt.min_string_length; name = "--min-string-length"; }
        else if (arg.rfind("--repeat-string-threshold=", 0) == 0) { intTarget = &opt.repeat_string_threshold; name = "--repeat-string-threshold"; }
        else if (arg.rfind("--repeat-number-threshold=", 0) == 0) { intTarget = &opt.repeat_number_threshold; name = "--repeat-number-threshold"; }
        if (intTarget) {
            std::string v = arg.substr(name.size() + 1);
            if (!parsePositiveInt(v, *intTarget)) {
                err = name + " 需要非负整数，收到 '" + v + "'";
                return false;
            }
            continue;
        }
        if (arg.rfind("--enable=", 0) == 0 || arg.rfind("--disable=", 0) == 0 ||
            arg.rfind("--severity=", 0) == 0 || arg.rfind("--config=", 0) == 0) {
            err = "选项 '" + arg + "' 的值不能为空";
            return false;
        }
        err = "选项 '" + arg + "' 尚未处理" + suggestOption(arg);
        return false;
    }
    // Mode flags are mutually exclusive with a source file by design: this
    // keeps `mtg lint --explain W1004` from quietly ignoring a typo'd file.
    int modes = (wantList ? 1 : 0) + (opt.explain ? 1 : 0) +
                (wantSelfTest ? 1 : 0) + (sawFile ? 1 : 0);
    if (modes > 1) {
        err = "一次只能指定一个操作：源文件、--list、--explain 或 --self-test";
        return false;
    }
    if (wantList) {
        opt.list_rules = true;
        opt.verbose = verbose;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Self test: exercised by `mtg lint --self-test`; no external fixtures.
// ---------------------------------------------------------------------------
inline int selfTest() {
    int passed = 0, failed = 0;
    auto check = [&](bool ok, const std::string& what) {
        if (ok) { ++passed; }
        else { ++failed; std::printf("[LINT SELFTEST] FAIL: %s\n", what.c_str()); }
    };

    // 1. Catalogue integrity.
    std::set<std::string> ids;
    bool unique = true;
    bool complete = true;
    for (const Rule& r : ruleCatalogue()) {
        if (!ids.insert(r.id).second) unique = false;
        if (!r.title[0] || !r.rationale[0] || !r.suggestion[0]) complete = false;
        if (findRule(r.id) == nullptr) complete = false;
    }
    check(unique, "rule ids are unique");
    check(complete, "every rule has a title, rationale and suggestion");
    check(findRule("w1001") != nullptr, "rule lookup is case insensitive");
    check(findRule("W9999") == nullptr, "unknown rule lookup fails");

    // 2. Lexer behaviour on strings, comments and UTF-8 identifiers.
    const std::string fixture =
        "create.mod Main::main() {\n"
        "    create.int unused = 1;\n"
        "    create.int n = 0;\n"
        "    do.emit::n / 0;\n"
        "    if (n == n) { do.emit::n; }\n"
        "    // TODO: finish this\n"
        "    return;\n"
        "    do.emit::99999;\n"
        "}\n";
    LexResult lr = lexSource(fixture);
    check(!lr.toks.empty(), "fixture tokenises");
    check(lr.comments.size() >= 1, "comments are collected");

    // 3. Rules fire on the fixture.
    Options opt;
    Context ctx = analyse(fixture, "<selftest>", opt);
    auto fired = [&](const char* id) {
        for (const Finding& f : ctx.findings) if (f.rule == id) return true;
        return false;
    };
    check(fired("W1001"), "W1001 fires on unused local");
    check(fired("W1004"), "W1004 fires on literal zero divisor");
    check(fired("W1005"), "W1005 fires on self comparison");
    check(fired("W1003"), "W1003 fires after bare return");
    check(fired("W1015"), "W1015 fires on TODO comment");
    check(!fired("W9999"), "no unknown rule is emitted");

    // 4. Suppression works.
    const std::string suppressed =
        "create.mod Main::main() {\n"
        "    create.int z = 0;\n"
        "    do.emit::z / 0; // mtg:ignore[W1004]\n"
        "}\n";
    Context ctx2 = analyse(suppressed, "<selftest>", opt);
    bool suppressedZero = false;
    for (const Finding& f : ctx2.findings) if (f.rule == "W1004") suppressedZero = true;
    check(!suppressedZero, "inline suppression removes W1004");

    // 5. JSON escaping.
    check(jsonEscape("a\"b\\c\n") == "a\\\"b\\\\c\\n", "JSON escaping is stable");

    // 6. Numeric helper.
    check(numericLiteralIsZero("0"), "zero literal detection: 0");
    check(numericLiteralIsZero("0.0"), "zero literal detection: 0.0");
    check(!numericLiteralIsZero("10"), "zero literal detection rejects 10");
    check(!numericLiteralIsZero("0x10"), "zero literal detection rejects 0x10");

    std::printf("[LINT SELFTEST] %d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// Entry point used by main()
// ---------------------------------------------------------------------------
inline int run(int argc, char** argv) {
    Options opt;
    std::string err;
    if (!parseLintArgs(argc, argv, opt, err)) {
        std::fprintf(stderr, "[LINT] %s\n", err.c_str());
        return 2;
    }
    if (opt.show_help) { printLintHelp(); return 0; }
    if (opt.list_rules) { printRuleList(opt.verbose); return 0; }
    if (opt.explain) { printRuleExplain(opt.explain_id); return 0; }
    // Self test is detected separately because it does not consume a file.
    for (int i = 2; i < argc; ++i) {
        if (std::string(argv[i]) == "--self-test") return selfTest();
    }
    if (opt.file.empty()) {
        std::fprintf(stderr, "用法: mtg lint <文件.wei> [选项]；mtg lint --help 查看详情\n");
        return 2;
    }

    std::string cfg = opt.config.empty() ? configPathFor(opt.file) : opt.config;
    std::ifstream probe(cfg.c_str());
    if (probe) {
        probe.close();
        if (!loadConfig(opt, cfg, err)) {
            std::fprintf(stderr, "[LINT] %s\n", err.c_str());
            return 2;
        }
    } else if (!opt.config.empty()) {
        std::fprintf(stderr, "[LINT] 无法读取配置文件 %s\n", cfg.c_str());
        return 2;
    }

    std::ifstream in(opt.file.c_str(), std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "[LINT] 无法读取源文件 %s\n", opt.file.c_str());
        return 2;
    }
    std::ostringstream buf;
    buf << in.rdbuf();
    const std::string src = buf.str();
    if (src.find('\0') != std::string::npos) {
        std::fprintf(stderr, "[LINT] %s 含 NUL 字节，不是文本文件\n", opt.file.c_str());
        return 2;
    }

    Context ctx = analyse(src, opt.file, opt);
    if (opt.json) {
        std::fputs(lintJson(ctx).c_str(), stdout);
    } else {
        printFindings(ctx);
        if (opt.show_stats) printStats(ctx);
    }
    bool fail = false;
    for (const Finding& f : ctx.findings) {
        if (f.severity == "error") fail = true;
        if (f.severity == "warning" && opt.fail_on_warning) fail = true;
        if (f.severity == "note" && opt.fail_on_note) fail = true;
    }
    return fail ? 1 : 0;
}

}  // namespace wei_lint

#endif  // MTG_LINT_ENGINE_H
