#include "StatusBar.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QSizeGrip>
#include <QTimer>

StatusBar::StatusBar(QWidget* parent)
    : QWidget(parent) {
    setFixedHeight(32);
    setObjectName(QStringLiteral("StatusBar"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 0, 2, 0);
    layout->setSpacing(0);

    m_stateIcon = new QLabel(this);
    m_stateIcon->setFixedSize(16, 16);
    layout->addWidget(m_stateIcon);
    layout->addSpacing(6);
    m_stateText = new QLabel(QStringLiteral("就绪"), this);
    m_stateText->setObjectName(QStringLiteral("StateText"));
    layout->addWidget(m_stateText);
    layout->addSpacing(10);
    layout->addWidget(makeSeparator());
    layout->addSpacing(6);

    m_buildTime = makeSegment(SvgIcons::Id::Clock, QStringLiteral("—"));
    m_problems = makeSegment(SvgIcons::Id::Problems, QStringLiteral("0 问题"));
    layout->addStretch(1);
    m_target = makeSegment(SvgIcons::Id::Target, QStringLiteral("win64"));
    m_dialect = makeSegment(SvgIcons::Id::Globe, QStringLiteral("Wei 27"));
    m_compiler = makeSegment(SvgIcons::Id::Chip, QStringLiteral("MTG"));
    layout->addSpacing(6);
    layout->addWidget(makeSeparator());
    layout->addSpacing(6);
    m_position = makeSegment(SvgIcons::Id::Cursor, QStringLiteral("行 1, 列 1"));
    m_lines = makeSegment(SvgIcons::Id::Lines, QStringLiteral("1 行"));
    m_encoding = makeSegment(SvgIcons::Id::Code, QStringLiteral("UTF-8"));

    m_grip = new QSizeGrip(this);
    m_grip->setFixedSize(16, 16);
    layout->addWidget(m_grip, 0, Qt::AlignBottom | Qt::AlignRight);

    m_spinTimer = new QTimer(this);
    m_spinTimer->setInterval(80);
    connect(m_spinTimer, &QTimer::timeout, this, [this]() {
        m_phase = (m_phase + 30) % 360;
        if (m_busy)
            m_stateIcon->setPixmap(SvgIcons::render(
                SvgIcons::document(SvgIcons::Id::Spinner, m_accent, m_phase), 16, 2.0));
        update();
    });

    applyTheme(false, QColor("#1c2333"), QColor("#69738a"), QColor("#5b57d6"));
}

StatusBar::Segment StatusBar::makeSegment(SvgIcons::Id id, const QString& text) {
    Segment seg;
    seg.id = id;
    seg.icon = new QLabel(this);
    seg.icon->setFixedSize(14, 14);
    seg.text = new QLabel(text, this);
    seg.text->setObjectName(QStringLiteral("StatusSegment"));
    auto* layout = qobject_cast<QHBoxLayout*>(this->layout());
    layout->addWidget(seg.icon);
    layout->addSpacing(5);
    layout->addWidget(seg.text);
    layout->addSpacing(14);
    return seg;
}

QWidget* StatusBar::makeSeparator() {
    auto* line = new QFrame(this);
    line->setFrameShape(QFrame::VLine);
    line->setFixedWidth(1);
    line->setFixedHeight(14);
    line->setStyleSheet(QStringLiteral("color:%1;").arg(m_dark ? QStringLiteral("#3a4458") : QStringLiteral("#e3e7f0")));
    return line;
}

void StatusBar::refreshIcons() {
    const QColor iconColor = m_muted;
    auto set = [&](const Segment& seg) {
        seg.icon->setPixmap(SvgIcons::pixmap(seg.id, iconColor, 14, 2.0));
        seg.text->setStyleSheet(QStringLiteral("color:%1;font-size:11px;font-family:Consolas,'Microsoft YaHei',monospace;")
                                .arg(m_fg.name()));
    };
    set(m_buildTime); set(m_problems); set(m_target); set(m_dialect);
    set(m_compiler); set(m_position); set(m_lines); set(m_encoding);
    updateStateIcon();
}

void StatusBar::updateStateIcon() {
    if (m_busy) {
        m_stateIcon->setPixmap(SvgIcons::render(
            SvgIcons::document(SvgIcons::Id::Spinner, m_accent, m_phase), 16, 2.0));
    } else {
        m_stateIcon->setPixmap(SvgIcons::pixmap(
            m_bad ? SvgIcons::Id::Error : SvgIcons::Id::Success,
            m_bad ? QColor("#d33d4c") : QColor("#12805a"), 16, 2.0));
    }
    m_stateText->setStyleSheet(QStringLiteral("color:%1;font-size:11.5px;font-weight:600;")
                               .arg(m_bad ? QStringLiteral("#d33d4c") : m_fg.name()));
}

void StatusBar::applyTheme(bool dark, const QColor& fg, const QColor& muted, const QColor& accent) {
    m_dark = dark;
    m_fg = fg;
    m_muted = muted;
    m_accent = accent;
    refreshIcons();
    update();
}

void StatusBar::setMessage(const QString& text, bool bad) {
    m_bad = bad;
    m_stateText->setText(text);
    updateStateIcon();
}

void StatusBar::setBusy(bool busy) {
    m_busy = busy;
    if (busy) m_spinTimer->start();
    else m_spinTimer->stop();
    updateStateIcon();
    update();
}

void StatusBar::setCompiler(const QString& text) { m_compiler.text->setText(text); }
void StatusBar::setDialect(const QString& text) { m_dialect.text->setText(text); }
void StatusBar::setTarget(const QString& text) { m_target.text->setText(text); }
void StatusBar::setBuildTime(qint64 ms) { m_buildTime.text->setText(QStringLiteral("%1 ms").arg(ms)); }
void StatusBar::setProblems(int count) { m_problems.text->setText(QStringLiteral("%1 问题").arg(count)); }
void StatusBar::setPosition(int line, int col) {
    m_position.text->setText(QStringLiteral("行 %1, 列 %2").arg(line).arg(col));
}
void StatusBar::setDocumentInfo(int lines, int chars) {
    m_lines.text->setText(QStringLiteral("%1 行 · %2 字符").arg(lines).arg(chars));
}

void StatusBar::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), QColor(m_dark ? "#1b202b" : "#ffffff"));
    painter.setPen(QColor(m_dark ? "#2c3444" : "#e7e6f2"));
    painter.drawLine(0, 0, width(), 0);
    if (m_busy) {
        const qreal x = (static_cast<qreal>(m_phase) / 360.0) * (width() + 160) - 160;
        QLinearGradient gradient(x, 0, x + 160, 0);
        QColor c = m_accent;
        gradient.setColorAt(0, QColor(c.red(), c.green(), c.blue(), 0));
        gradient.setColorAt(0.5, c);
        gradient.setColorAt(1, QColor(c.red(), c.green(), c.blue(), 0));
        painter.fillRect(QRectF(0, 0, width(), 2), QColor(c.red(), c.green(), c.blue(), 35));
        painter.fillRect(QRectF(x, 0, 160, 2), gradient);
    }
}
