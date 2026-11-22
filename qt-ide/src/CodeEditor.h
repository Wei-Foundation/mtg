#pragma once

#include <QPlainTextEdit>
#include <QSet>
#include <QVector>

#include "wei_core.h"
#include "WeiHighlighter.h"

class QListWidget;
class QPaintEvent;
class QResizeEvent;
class QKeyEvent;
class QMouseEvent;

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

    // Debugging support
    void setBreakpoints(const QSet<int>& lines) { m_breakpoints = lines; update(); m_gutter->update(); }
    QSet<int> breakpoints() const { return m_breakpoints; }
    void toggleBreakpoint(int line);
    void setDebugLine(int line);
    int debugLine() const { return m_debugLine; }
    void toggleBreakpointAtY(int y);

    int gutterWidth() const;
    void gutterPaintEvent(QPaintEvent* event);

signals:
    void cursorChanged(int line, int col);
    void saveRequested();
    void breakpointsChanged();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private slots:
    void updateGutterWidth(int newBlockCount);
    void updateGutter(const QRect& rect, int dy);
    void onCursorPositionChanged();
    void highlightCurrentLine();

private:
    void showCompletion();
    void hideCompletion();
    void applyCompletion();
    void changeIndentation(bool outdent);
    void toggleComment();
    QString currentWord(int* startPos) const;
    int lineAtY(int y) const;
    void drawIndentGuides(QPainter& painter);

    QWidget* m_gutter = nullptr;
    WeiHighlighter* m_highlighter = nullptr;
    QListWidget* m_popup = nullptr;
    QVector<wei::Diagnostic> m_diagnostics;
    QVector<wei::Completion> m_completions;
    QSet<int> m_breakpoints;
    int m_debugLine = 0;
    int m_wordStart = 0;
    bool m_dark = true;
};
