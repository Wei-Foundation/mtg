#pragma once

#include <QPlainTextEdit>
#include <QVector>

#include "wei_core.h"
#include "WeiHighlighter.h"

class QListWidget;
class QPaintEvent;
class QResizeEvent;
class QKeyEvent;

class CodeEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit CodeEditor(QWidget* parent = nullptr);
    ~CodeEditor() override;

    void setDialect(wei::Dialect d) { m_highlighter->setDialect(d); }
    wei::Dialect dialect() const { return m_highlighter->dialect(); }
    void setDark(bool dark);
    void setFontSize(int pointSize);
    void setDiagnostics(const QVector<wei::Diagnostic>& diags);
    void jumpTo(int line, int col);

    int lineNumberAreaWidth() const;
    void lineNumberAreaPaintEvent(QPaintEvent* event);

signals:
    void cursorChanged(int line, int col);
    void saveRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect& rect, int dy);
    void onCursorPositionChanged();
    void highlightCurrentLine();

private:
    void showCompletion();
    void hideCompletion();
    void applyCompletion();
    void changeIndentation(bool outdent);
    void toggleComment();
    QString currentWord(int* startPos) const;

    QWidget* m_lineNumberArea = nullptr;
    WeiHighlighter* m_highlighter = nullptr;
    QListWidget* m_popup = nullptr;
    QVector<wei::Diagnostic> m_diagnostics;
    QVector<wei::Completion> m_completions;
    int m_wordStart = 0;
    bool m_dark = false;
};
