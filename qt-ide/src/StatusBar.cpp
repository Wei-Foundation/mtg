#include "StatusBar.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>

StatusBar::StatusBar(QWidget* parent) : QWidget(parent) {
    setFixedHeight(22);
    setObjectName(QStringLiteral("StatusBar"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 0, 8, 0);
    layout->setSpacing(14);

    m_problems = addField(QStringLiteral("✗ 0    ⚠ 0"));
    m_build = addField(QStringLiteral(""));
    layout->addStretch(1);
    m_message = addField(QStringLiteral("就绪"));
    layout->addStretch(1);
    m_position = addField(QStringLiteral("Ln 1, Col 1"));
    m_lines = addField(QStringLiteral("4 行"));
    m_encoding = addField(QStringLiteral("UTF-8"));
    m_dialect = addField(QStringLiteral("Wei 27"));
    m_target = addField(QStringLiteral("win64"));
    m_compiler = addField(QStringLiteral("MTG"));

    const QString style = QStringLiteral(
        "color: #ffffff; font-size: 12px; font-family: 'Segoe UI', 'Microsoft YaHei', sans-serif;");
    for (QLabel* label : findChildren<QLabel*>()) label->setStyleSheet(style);
}

QLabel* StatusBar::addField(const QString& text, int stretch) {
    auto* label = new QLabel(text, this);
    label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto* box = qobject_cast<QHBoxLayout*>(layout());
    if (stretch) box->setStretchFactor(label, stretch);
    box->addWidget(label);
    return label;
}

void StatusBar::setMessage(const QString& text, bool bad) {
    m_bad = bad;
    m_message->setText(text);
}

void StatusBar::setBusy(bool busy) {
    if (busy) m_message->setText(QStringLiteral("忙碌…"));
}

void StatusBar::setCompiler(const QString& text) { m_compiler->setText(text); }
void StatusBar::setDialect(const QString& text) { m_dialect->setText(text); }
void StatusBar::setTarget(const QString& text) { m_target->setText(text); }
void StatusBar::setBuildTime(qint64 ms) { m_build->setText(QStringLiteral("%1 ms").arg(ms)); }
void StatusBar::setProblems(int errors, int warnings) {
    m_errors = errors;
    m_warnings = warnings;
    m_problems->setText(QStringLiteral("✗ %1    ⚠ %2").arg(errors).arg(warnings));
}
void StatusBar::setPosition(int line, int col) {
    m_position->setText(QStringLiteral("Ln %1, Col %2").arg(line).arg(col));
}
void StatusBar::setDocumentInfo(int lines, int chars) {
    m_lines->setText(QStringLiteral("%1 行 · %2 字符").arg(lines).arg(chars));
}

void StatusBar::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), QColor("#007acc"));
}
