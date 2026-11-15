// Wei Studio - Qt-free core (C++17).
// Language tables, tokenizer, diagnostic parsing and helper logic live here so
// that they can be compiled and unit-tested without any Qt installation.
#pragma once

#include <string>
#include <vector>

namespace wei {

enum class Dialect { Wei27 = 0, Chinese = 1, Classical = 2 };

enum class TokenKind {
    Plain, Keyword, Type, Builtin, String, Number,
    Comment, Operator, Punct, Function, Ident
};

struct Token {
    TokenKind kind = TokenKind::Plain;
    std::string text;
};

struct Diagnostic {
    std::string severity;   // error / warning / note
    std::string code;       // E0277 ...
    std::string message;
    std::string file;
    std::string raw;        // full rendered diagnostic block
    std::string stage;
    std::string prediction;
    std::string next;
    std::vector<std::string> help;
    int line = 0;
    int col = 0;
};

struct Snippet {
    std::string label;
    std::string detail;
    std::string text;
    Dialect dialect = Dialect::Wei27;
};

struct Symbol {
    std::string name;
    std::string text;
    std::string kind;       // func / part
    int line = 0;
};

struct Completion {
    std::string label;
    std::string insert;
    std::string detail;
    std::string kind;       // keyword / builtin / snippet / ident
};

const char* dialectName(Dialect d);              // "Wei 27" / "中文" / "文言"
const char* dialectKey(Dialect d);               // "wei27" / "zh" / "wenyan"
const char* dialectArg(Dialect d);               // "" / "zh" / "wenyan" (mtg -std:)
Dialect dialectFromKey(const std::string& key);

const std::vector<std::string>& keywords(Dialect d);
const std::vector<std::string>& builtins();
const std::vector<Snippet>& snippets();

// Tokenize one source line (no newline characters inside).
std::vector<Token> tokenizeLine(const std::string& line, Dialect d);

// Parse MTG's rich diagnostic text into clickable problem entries.
std::vector<Diagnostic> parseDiagnostics(const std::string& text);

// Normalize program output for the example verifier (CRLF, NUL, trailing blanks).
std::string normalizeOutput(const std::string& text);

// Completion candidates, sorted by prefix match then kind priority.
std::vector<Completion> completions(const std::string& prefix, Dialect d, const std::string& code);

// Extract create.mod / create.func / part declarations for the outline view.
std::vector<Symbol> outline(const std::string& code);

std::string htmlEscape(const std::string& s);

} // namespace wei
