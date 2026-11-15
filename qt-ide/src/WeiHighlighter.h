#pragma once

#include <QSyntaxHighlighter>
#include <QTextCharFormat>

#include "wei_core.h"

class WeiHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit WeiHighlighter(QTextDocument* parent = nullptr);

    void setDialect(wei::Dialect d);
    void setDark(bool dark);
    wei::Dialect dialect() const { return m_dialect; }

protected:
    void highlightBlock(const QString& text) override;

private:
    void buildFormats();
    static QTextCharFormat makeFormat(const QString& color, bool bold = false, bool italic = false);

    QTextCharFormat m_formats[11];
    wei::Dialect m_dialect = wei::Dialect::Wei27;
    bool m_dark = false;
};
