#include "WeiHighlighter.h"

#include <QColor>
#include <QFont>
#include <QString>

WeiHighlighter::WeiHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent) {
    buildFormats();
}

QTextCharFormat WeiHighlighter::makeFormat(const QString& color, bool bold, bool italic) {
    QTextCharFormat f;
    f.setForeground(QColor(color));
    f.setFontWeight(bold ? QFont::DemiBold : QFont::Normal);
    f.setFontItalic(italic);
    return f;
}

void WeiHighlighter::buildFormats() {
    const bool dark = m_dark;
    auto set = [&](wei::TokenKind k, const QString& light, const QString& darkColor,
                   bool bold = false, bool italic = false) {
        m_formats[static_cast<int>(k)] = makeFormat(dark ? darkColor : light, bold, italic);
    };
    using K = wei::TokenKind;
    set(K::Keyword,  "#7a3ee0", "#b39aff", true);
    set(K::Type,     "#0b7285", "#5cc7d8");
    set(K::Builtin,  "#0f766e", "#58cfb7");
    set(K::String,   "#b4530a", "#e3a26b");
    set(K::Number,   "#1d4ed8", "#86a9ff");
    set(K::Comment,  "#8b95a8", "#6e7b92", false, true);
    set(K::Operator, "#52607a", "#a8b4ca");
    set(K::Punct,    "#7a859b", "#8d99ad");
    set(K::Function, "#2557b8", "#83b4ff");
    m_formats[static_cast<int>(K::Plain)] = QTextCharFormat();
    m_formats[static_cast<int>(K::Ident)] = QTextCharFormat();
}

void WeiHighlighter::setDialect(wei::Dialect d) {
    if (m_dialect == d) return;
    m_dialect = d;
    rehighlight();
}

void WeiHighlighter::setDark(bool dark) {
    if (m_dark == dark) return;
    m_dark = dark;
    buildFormats();
    rehighlight();
}

void WeiHighlighter::highlightBlock(const QString& text) {
    const QByteArray utf8 = text.toUtf8();
    const std::string line(utf8.constData(), static_cast<size_t>(utf8.size()));
    const auto tokens = wei::tokenizeLine(line, m_dialect);
    int pos = 0;
    for (const auto& token : tokens) {
        const QString part = QString::fromUtf8(token.text.data(), static_cast<int>(token.text.size()));
        const int len = part.length();  // QString (UTF-16) units, not bytes
        if (len > 0 && token.kind != wei::TokenKind::Plain && token.kind != wei::TokenKind::Ident)
            setFormat(pos, len, m_formats[static_cast<int>(token.kind)]);
        pos += len;
    }
}
