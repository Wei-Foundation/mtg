#include "CodeEditor.h"

#include <QAbstractItemView>
#include <QColor>
#include <QFontMetrics>
#include <QFrame>
#include <QHash>
#include <QKeyEvent>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMouseEvent>
#include <QPainter>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextEdit>

namespace {
class Gutter : public QWidget {
public:
    explicit Gutter(CodeEditor* editor) : QWidget(editor), m_editor(editor) {}
    QSize sizeHint() const override { return QSize(m_editor->gutterWidth(), 0); }
protected:
    void paintEvent(QPaintEvent* event) override { m_editor->gutterPaintEvent(event); }
    void mousePressEvent(QMouseEvent* event) override { m_editor->toggleBreakpointAtY(event->pos().y()); }
private:
    CodeEditor* m_editor;
};
} // namespace

CodeEditor::CodeEditor(QWidget* parent)
    : QPlainTextEdit(parent) {
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFrameStyle(QFrame::NoFrame);
    // VS Code editor font: 13px Consolas, 4-space tab.
    QFont f("Consolas", 10);
    f.setStyleHint(QFont::Monospace);
    setFont(f);
    setTabStopDistance(4.0 * QFontMetrics(f).horizontalAdvance(QLatin1Char(' ')));

    m_gutter = new Gutter(this);
    m_highlighter = new WeiHighlighter(document());

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateGutterWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateGutter);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::onCursorPositionChanged);

    m_popup = new QListWidget();
    m_popup->setWindowFlags(Qt::Popup);
    m_popup->setFocusPolicy(Qt::NoFocus);
    m_popup->setUniformItemSizes(true);
    m_popup->hide();
    connect(m_popup, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        m_popup->setCurrentItem(item);
        applyCompletion();
    });

    updateGutterWidth(0);
    highlightCurrentLine();
}

CodeEditor::~CodeEditor() { delete m_popup; }

void CodeEditor::setDark(bool dark) {
    m_dark = dark;
    m_highlighter->setDark(dark);
    highlightCurrentLine();
    m_gutter->update();
    update();
}

void CodeEditor::setFontSize(int pointSize) {
    QFont f = font();
    f.setPointSize(pointSize);
    setFont(f);
    setTabStopDistance(4.0 * QFontMetrics(f).horizontalAdvance(QLatin1Char(' ')));
    updateGutterWidth(blockCount());
}

void CodeEditor::setDiagnostics(const QVector<wei::Diagnostic>& diags) {
    m_diagnostics = diags;
    highlightCurrentLine();
    m_gutter->update();
}

void CodeEditor::jumpTo(int line, int col) {
    QTextBlock block = document()->findBlockByNumber(qMax(0, line - 1));
    if (!block.isValid()) return;
    QTextCursor cursor(block);
    cursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, qMax(0, col - 1));
    setTextCursor(cursor);
    ensureCursorVisible();
    setFocus();
}

int CodeEditor::gutterWidth() const {
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) { max /= 10; ++digits; }
    // breakpoint glyph + line number + padding
    return 16 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits + 16;
}

void CodeEditor::updateGutterWidth(int) { setViewportMargins(gutterWidth(), 0, 0, 0); }

void CodeEditor::updateGutter(const QRect& rect, int dy) {
    if (dy) m_gutter->scroll(0, dy);
    else m_gutter->update(0, rect.y(), m_gutter->width(), rect.height());
    if (rect.contains(viewport()->rect().center())) updateGutterWidth(0);
}

void CodeEditor::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    m_gutter->setGeometry(QRect(cr.left(), cr.top(), gutterWidth(), cr.height()));
}

void CodeEditor::paintEvent(QPaintEvent* event) {
    QPlainTextEdit::paintEvent(event);
    QPainter painter(viewport());
    drawIndentGuides(painter);
}

void CodeEditor::drawIndentGuides(QPainter& painter) {
    // Subtle vertical indent guides, like VS Code's editorIndentGuide.
    const qreal tab = tabStopDistance();
    painter.setPen(QPen(QColor(m_dark ? "#404040" : "#d3d3d3"), 1, Qt::SolidLine));
    const int lineH = fontMetrics().height();
    const QRect viewportRect = viewport()->rect();

    QTextBlock block = firstVisibleBlock();
    while (block.isValid()) {
        const QRectF geo = blockBoundingGeometry(block).translated(contentOffset());
        if (geo.top() > viewportRect.bottom()) break;
        if (block.isVisible() && geo.bottom() >= viewportRect.top()) {
            const int y = static_cast<int>(geo.top());
            const QString text = block.text();
            int spaces = 0;
            while (spaces < text.size() && text.at(spaces) == QLatin1Char(' ')) ++spaces;
            const int levels = spaces / 4;
            for (int l = 1; l <= levels; ++l) {
                const int x = static_cast<int>(l * tab) - 1;
                painter.drawLine(x, y, x, y + lineH);
            }
        }
        block = block.next();
    }
}

void CodeEditor::gutterPaintEvent(QPaintEvent* event) {
    QPainter painter(m_gutter);
    // VS Code gutter background matches editor (#1e1e1e / #ffffff)
    painter.fillRect(event->rect(), QColor(m_dark ? "#1e1e1e" : "#ffffff"));

    QSet<int> errorLines;
    for (const auto& d : m_diagnostics) if (d.line > 0) errorLines.insert(d.line);

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = static_cast<int>(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + static_cast<int>(blockBoundingRect(block).height());
    const int current = textCursor().blockNumber() + 1;

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const int number = blockNumber + 1;

            // Breakpoint glyph
            if (m_breakpoints.contains(number)) {
                painter.setBrush(QColor("#e51400"));
                painter.setPen(Qt::NoPen);
                painter.drawEllipse(5, top + (fontMetrics().height() - 8) / 2, 8, 8);
            }

            // Current debug line arrow
            if (number == m_debugLine) {
                painter.setPen(QColor("#e5c07b"));
                QFont arrow = font();
                arrow.setBold(true);
                painter.setFont(arrow);
                painter.drawText(2, top, fontMetrics().height(), fontMetrics().height(),
                                 Qt::AlignCenter, QStringLiteral(">"));
                painter.setFont(font());
            }

            const bool bad = errorLines.contains(number);
            painter.setPen(bad ? QColor("#f14c4c")
                               : (number == current ? QColor(m_dark ? "#c6c6c6" : "#333333")
                                                    : QColor(m_dark ? "#6e7681" : "#a0a0a0")));
            painter.setFont(font());
            painter.drawText(16, top, gutterWidth() - 20,
                             fontMetrics().height(), Qt::AlignRight, QString::number(number));
        }
        block = block.next();
        top = bottom;
        bottom = top + static_cast<int>(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

int CodeEditor::lineAtY(int y) const {
    QTextBlock block = firstVisibleBlock();
    int top = static_cast<int>(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + static_cast<int>(blockBoundingRect(block).height());
    int number = block.blockNumber() + 1;
    while (block.isValid()) {
        if (y >= top && y < bottom) return number;
        block = block.next();
        top = bottom;
        bottom = top + static_cast<int>(blockBoundingRect(block).height());
        ++number;
    }
    return 0;
}

void CodeEditor::toggleBreakpointAtY(int y) {
    const int line = lineAtY(y);
    if (line > 0) toggleBreakpoint(line);
}

void CodeEditor::toggleBreakpoint(int line) {
    if (line <= 0) return;
    if (m_breakpoints.contains(line)) m_breakpoints.remove(line);
    else m_breakpoints.insert(line);
    m_gutter->update();
    emit breakpointsChanged();
}

void CodeEditor::setDebugLine(int line) {
    m_debugLine = line;
    highlightCurrentLine();
    m_gutter->update();
    if (line > 0) {
        QTextBlock block = document()->findBlockByNumber(line - 1);
        if (block.isValid()) {
            QTextCursor cursor(block);
            setTextCursor(cursor);
            ensureCursorVisible();
        }
    }
}

void CodeEditor::onCursorPositionChanged() {
    const QTextCursor c = textCursor();
    emit cursorChanged(c.blockNumber() + 1, c.columnNumber() + 1);
    highlightCurrentLine();
    m_gutter->update();
}

void CodeEditor::highlightCurrentLine() {
    QList<QTextEdit::ExtraSelection> selections;
    if (!isReadOnly()) {
        QTextEdit::ExtraSelection sel;
        sel.format.setBackground(QColor(m_dark ? "#282828" : "#f2f2f2"));
        sel.format.setProperty(QTextFormat::FullWidthSelection, true);
        sel.cursor = textCursor();
        sel.cursor.clearSelection();
        selections.append(sel);
    }
    for (const auto& d : m_diagnostics) {
        if (d.line <= 0) continue;
        QTextBlock block = document()->findBlockByNumber(d.line - 1);
        if (!block.isValid()) continue;
        QTextEdit::ExtraSelection err;
        err.cursor = QTextCursor(block);
        err.cursor.select(QTextCursor::LineUnderCursor);
        err.format.setBackground(QColor(m_dark ? "#5a1d1d" : "#fdecee"));
        err.format.setProperty(QTextFormat::FullWidthSelection, true);
        selections.append(err);
    }
    // Debug current line highlight
    if (m_debugLine > 0) {
        QTextBlock block = document()->findBlockByNumber(m_debugLine - 1);
        if (block.isValid()) {
            QTextEdit::ExtraSelection sel;
            sel.cursor = QTextCursor(block);
            sel.cursor.select(QTextCursor::LineUnderCursor);
            sel.format.setBackground(QColor(m_dark ? "#4d3f22" : "#fff3cd"));
            sel.format.setProperty(QTextFormat::FullWidthSelection, true);
            selections.append(sel);
        }
    }
    setExtraSelections(selections);
}

QString CodeEditor::currentWord(int* startPos) const {
    const QTextCursor c = textCursor();
    const QString line = c.block().text();
    const int local = c.position() - c.block().position();
    int i = local;
    while (i > 0) {
        const QChar ch = line.at(i - 1);
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_')) --i;
        else break;
    }
    *startPos = c.block().position() + i;
    return line.mid(i, local - i);
}

void CodeEditor::showCompletion() {
    int start = 0;
    const QString word = currentWord(&start);
    const QByteArray code = toPlainText().toUtf8();
    const std::vector<wei::Completion> found = wei::completions(
        word.toUtf8().toStdString(), dialect(),
        std::string(code.constData(), static_cast<size_t>(code.size())));
    m_completions.clear();
    for (const auto& item : found) m_completions.append(item);
    m_wordStart = start;
    if (m_completions.isEmpty()) { hideCompletion(); return; }
    m_popup->clear();
    for (const auto& c : m_completions)
        new QListWidgetItem(QString::fromUtf8(c.label.c_str(), static_cast<int>(c.label.size()))
                            + "    " + QString::fromUtf8(c.detail.c_str(), static_cast<int>(c.detail.size())),
                            m_popup);
    m_popup->setCurrentRow(0);
    const QRect cr = cursorRect();
    m_popup->move(mapToGlobal(QPoint(cr.left(), cr.bottom() + 2)));
    m_popup->resize(360, 220);
    m_popup->show();
}

void CodeEditor::hideCompletion() { m_popup->hide(); }

void CodeEditor::applyCompletion() {
    const int row = m_popup->currentRow();
    if (row < 0 || row >= m_completions.size()) { hideCompletion(); return; }
    const wei::Completion& c = m_completions[row];
    QTextCursor tc = textCursor();
    const int end = tc.position();
    tc.setPosition(m_wordStart);
    tc.setPosition(end, QTextCursor::KeepAnchor);
    tc.insertText(QString::fromUtf8(c.insert.c_str(), static_cast<int>(c.insert.size())));
    setTextCursor(tc);
    hideCompletion();
}

void CodeEditor::changeIndentation(bool outdent) {
    QTextCursor c = textCursor();
    const int first = document()->findBlock(c.selectionStart()).blockNumber();
    const int last = document()->findBlock(c.selectionEnd()).blockNumber();
    c.beginEditBlock();
    for (int i = first; i <= last; ++i) {
        QTextBlock block = document()->findBlockByNumber(i);
        if (!block.isValid()) continue;
        QTextCursor line(block);
        const QString text = block.text();
        if (outdent) {
            int n = 0;
            while (n < 4 && n < text.size() && text.at(n) == QLatin1Char(' ')) ++n;
            if (n > 0) {
                line.setPosition(block.position());
                line.setPosition(block.position() + n, QTextCursor::KeepAnchor);
                line.removeSelectedText();
            }
        } else {
            line.insertText(QString::fromLatin1("    "));
        }
    }
    c.endEditBlock();
    update();
}

void CodeEditor::toggleComment() {
    QTextCursor c = textCursor();
    const int first = document()->findBlock(c.selectionStart()).blockNumber();
    const int last = document()->findBlock(c.selectionEnd()).blockNumber();
    bool allCommented = true;
    for (int i = first; i <= last; ++i) {
        const QString t = document()->findBlockByNumber(i).text();
        const QString trimmed = t.trimmed();
        if (!trimmed.isEmpty() && !trimmed.startsWith(QLatin1String("//"))) { allCommented = false; break; }
    }
    c.beginEditBlock();
    for (int i = first; i <= last; ++i) {
        QTextBlock block = document()->findBlockByNumber(i);
        if (!block.isValid()) continue;
        QTextCursor line(block);
        const QString text = block.text();
        if (allCommented) {
            const int p = text.indexOf(QLatin1String("//"));
            if (p >= 0) {
                const int erase = (p + 2 < text.size() && text.at(p + 2) == QLatin1Char(' ')) ? 3 : 2;
                line.setPosition(block.position() + p);
                line.setPosition(block.position() + p + erase, QTextCursor::KeepAnchor);
                line.removeSelectedText();
            }
        } else {
            int indent = 0;
            while (indent < text.size() && text.at(indent) == QLatin1Char(' ')) ++indent;
            line.setPosition(block.position() + indent);
            line.insertText(QString::fromLatin1("// "));
        }
    }
    c.endEditBlock();
}

void CodeEditor::keyPressEvent(QKeyEvent* event) {
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    const bool shift = event->modifiers() & Qt::ShiftModifier;
    const int key = event->key();

    if (m_popup->isVisible()) {
        if (key == Qt::Key_Down || key == Qt::Key_Up) {
            const int next = (m_popup->currentRow() + (key == Qt::Key_Down ? 1 : -1)
                              + m_popup->count()) % qMax(1, m_popup->count());
            m_popup->setCurrentRow(next);
            return;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Tab) {
            applyCompletion();
            return;
        }
        if (key == Qt::Key_Escape) { hideCompletion(); return; }
    }

    if (key == Qt::Key_Tab || key == Qt::Key_Backtab) {
        changeIndentation(key == Qt::Key_Backtab || shift);
        return;
    }
    if (ctrl && key == Qt::Key_Space) { showCompletion(); return; }
    if (ctrl && key == Qt::Key_S) { emit saveRequested(); return; }
    if (ctrl && key == Qt::Key_Slash) { toggleComment(); return; }
    if (ctrl && key == Qt::Key_F2) {
        const int line = textCursor().blockNumber() + 1;
        toggleBreakpoint(line);
        return;
    }

    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        const QString line = textCursor().block().text();
        QString indent;
        for (QChar ch : line) { if (ch == QLatin1Char(' ') || ch == QLatin1Char('\t')) indent += ch; else break; }
        if (line.trimmed().endsWith(QLatin1Char('{'))) indent += QString::fromLatin1("    ");
        if (!indent.isEmpty()) {
            QPlainTextEdit::keyPressEvent(event);
            insertPlainText(indent);
            return;
        }
    }

    const QString typed = event->text();
    static const QHash<QString, QString> pairs = {
        { QStringLiteral("("), QStringLiteral(")") },
        { QStringLiteral("["), QStringLiteral("]") },
        { QStringLiteral("{"), QStringLiteral("}") },
        { QStringLiteral("\""), QStringLiteral("\"") },
        { QStringLiteral("'"), QStringLiteral("'") }
    };
    if (!ctrl && pairs.contains(typed)) {
        const QString close = pairs.value(typed);
        QTextCursor c = textCursor();
        const QChar next = document()->characterAt(c.position());
        if (!c.hasSelection() && next == close.at(0)) {
            c.movePosition(QTextCursor::NextCharacter);
            setTextCursor(c);
            return;
        }
        const QString selected = c.selectedText();
        c.insertText(typed + selected + close);
        c.movePosition(QTextCursor::PreviousCharacter, QTextCursor::MoveAnchor, close.size());
        setTextCursor(c);
        return;
    }

    QPlainTextEdit::keyPressEvent(event);
}

void CodeEditor::mousePressEvent(QMouseEvent* event) {
    QPlainTextEdit::mousePressEvent(event);
}
