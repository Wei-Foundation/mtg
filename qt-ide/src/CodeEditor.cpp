#include "CodeEditor.h"

#include <QAbstractItemView>
#include <QColor>
#include <QFontMetrics>
#include <QFrame>
#include <QHash>
#include <QKeyEvent>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPainter>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextEdit>

namespace {
class LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(CodeEditor* editor) : QWidget(editor), m_editor(editor) {}
    QSize sizeHint() const override { return QSize(m_editor->lineNumberAreaWidth(), 0); }
protected:
    void paintEvent(QPaintEvent* event) override { m_editor->lineNumberAreaPaintEvent(event); }
private:
    CodeEditor* m_editor;
};
} // namespace

CodeEditor::CodeEditor(QWidget* parent)
    : QPlainTextEdit(parent) {
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFrameStyle(QFrame::NoFrame);
    QFont f("Consolas", 12);
    f.setStyleHint(QFont::Monospace);
    setFont(f);
    setTabStopDistance(4.0 * QFontMetrics(f).horizontalAdvance(QLatin1Char(' ')));

    m_lineNumberArea = new LineNumberArea(this);
    m_highlighter = new WeiHighlighter(document());

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateLineNumberArea);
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

    updateLineNumberAreaWidth(0);
    highlightCurrentLine();
}

CodeEditor::~CodeEditor() {
    delete m_popup;
}

void CodeEditor::setDark(bool dark) {
    m_dark = dark;
    m_highlighter->setDark(dark);
    highlightCurrentLine();
    m_lineNumberArea->update();
}

void CodeEditor::setFontSize(int pointSize) {
    QFont f = font();
    f.setPointSize(pointSize);
    setFont(f);
    setTabStopDistance(4.0 * QFontMetrics(f).horizontalAdvance(QLatin1Char(' ')));
    updateLineNumberAreaWidth(blockCount());
}

void CodeEditor::setDiagnostics(const QVector<wei::Diagnostic>& diags) {
    m_diagnostics = diags;
    highlightCurrentLine();
    m_lineNumberArea->update();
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

int CodeEditor::lineNumberAreaWidth() const {
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) { max /= 10; ++digits; }
    return 18 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits + 12;
}

void CodeEditor::updateLineNumberAreaWidth(int) {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect& rect, int dy) {
    if (dy) m_lineNumberArea->scroll(0, dy);
    else m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
    if (rect.contains(viewport()->rect().center())) updateLineNumberAreaWidth(0);
}

void CodeEditor::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    m_lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent* event) {
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), m_dark ? QColor("#151a23") : QColor("#fafbfe"));
    painter.setPen(QColor(m_dark ? "#2c3444" : "#e3e7f0"));
    painter.drawLine(m_lineNumberArea->width() - 1, event->rect().top(),
                     m_lineNumberArea->width() - 1, event->rect().bottom());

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
            const bool bad = errorLines.contains(number);
            painter.setPen(bad ? QColor("#d33d4c")
                               : (number == current ? QColor(m_dark ? "#e4e9f4" : "#1c2333")
                                                    : QColor(m_dark ? "#6e7a91" : "#9aa3b5")));
            painter.setFont(font());
            painter.drawText(0, top, m_lineNumberArea->width() - 9,
                             fontMetrics().height(), Qt::AlignRight, QString::number(number));
            if (bad) {
                painter.setBrush(QColor("#d33d4c"));
                painter.setPen(Qt::NoPen);
                painter.drawEllipse(5, top + (fontMetrics().height() - 5) / 2, 5, 5);
                painter.setPen(QColor("#d33d4c"));
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + static_cast<int>(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void CodeEditor::onCursorPositionChanged() {
    const QTextCursor c = textCursor();
    emit cursorChanged(c.blockNumber() + 1, c.columnNumber() + 1);
    highlightCurrentLine();
    m_lineNumberArea->update();
}

void CodeEditor::highlightCurrentLine() {
    QList<QTextEdit::ExtraSelection> selections;
    if (!isReadOnly()) {
        QTextEdit::ExtraSelection sel;
        sel.format.setBackground(QColor(m_dark ? "#212838" : "#f3f5fc"));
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
        err.format.setBackground(QColor(m_dark ? "#40242c" : "#fdecee"));
        err.format.setProperty(QTextFormat::FullWidthSelection, true);
        selections.append(err);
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

void CodeEditor::hideCompletion() {
    m_popup->hide();
}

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
        changeIndentation(key == Qt::Key_Backtab || (event->modifiers() & Qt::ShiftModifier));
        return;
    }
    if (ctrl && key == Qt::Key_Space) { showCompletion(); return; }
    if (ctrl && key == Qt::Key_S) { emit saveRequested(); return; }
    if (ctrl && key == Qt::Key_Slash) { toggleComment(); return; }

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
