#include "UiAnimations.h"

#include "HiDPI.h"
#include "SvgIcons.h"

#include <QAbstractButton>
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QRectF>
#include <QSequentialAnimationGroup>
#include <QTimer>

namespace ui {

void windowEntrance(QWidget* window) {
    if (!window) return;
    window->setWindowOpacity(0.0);

    const QRect end = window->geometry();
    QRect start = end;
    start.setWidth(static_cast<int>(end.width() * 0.97));
    start.setHeight(static_cast<int>(end.height() * 0.97));
    start.moveCenter(end.center());
    start.translate(0, 12);

    auto* fade = new QPropertyAnimation(window, "windowOpacity", window);
    fade->setDuration(380);
    fade->setStartValue(0.0);
    fade->setEndValue(1.0);
    fade->setEasingCurve(QEasingCurve::OutCubic);

    auto* geometry = new QPropertyAnimation(window, "geometry", window);
    geometry->setDuration(540);
    geometry->setStartValue(start);
    geometry->setEndValue(end);
    geometry->setEasingCurve(QEasingCurve::OutBack);

    auto* group = new QParallelAnimationGroup(window);
    group->addAnimation(fade);
    group->addAnimation(geometry);
    group->start(QAbstractAnimation::DeleteWhenStopped);
}

void themeCrossfade(QWidget* window, const std::function<void()>& swap) {
    if (!window) return;
    auto* out = new QPropertyAnimation(window, "windowOpacity", window);
    out->setDuration(130);
    out->setStartValue(1.0);
    out->setEndValue(0.18);
    out->setEasingCurve(QEasingCurve::InQuad);

    auto* in = new QPropertyAnimation(window, "windowOpacity", window);
    in->setDuration(230);
    in->setStartValue(0.18);
    in->setEndValue(1.0);
    in->setEasingCurve(QEasingCurve::OutCubic);

    auto* sequence = new QSequentialAnimationGroup(window);
    sequence->addAnimation(out);
    sequence->addAnimation(in);
    QObject::connect(out, &QPropertyAnimation::finished, window, [swap]() { swap(); });
    sequence->start(QAbstractAnimation::DeleteWhenStopped);
}

void fadeInWidget(QWidget* widget) {
    if (!widget) return;
    auto* effect = qobject_cast<QGraphicsOpacityEffect*>(widget->graphicsEffect());
    if (!effect) {
        effect = new QGraphicsOpacityEffect(widget);
        widget->setGraphicsEffect(effect);
    }
    auto* animation = new QPropertyAnimation(effect, "opacity", widget);
    animation->setDuration(210);
    animation->setStartValue(0.4);
    animation->setEndValue(1.0);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void pulseWidget(QWidget* widget) {
    auto* button = qobject_cast<QAbstractButton*>(widget);
    if (!button) return;
    auto* animation = new QPropertyAnimation(button, "iconSize", button);
    animation->setDuration(200);
    animation->setStartValue(QSize(13, 13));
    animation->setEndValue(QSize(16, 16));
    animation->setEasingCurve(QEasingCurve::OutElastic);
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

} // namespace ui

/* ---------------- Toast ---------------- */

Toast::Toast(QWidget* host) : QWidget(host) {
    setAttribute(Qt::WA_TranslucentBackground, true);
    hide();
}

void Toast::showMessage(const QString& text, bool bad) {
    m_text = text;
    m_bad = bad;

    const QFontMetrics metrics(font());
    const int textWidth = metrics.horizontalAdvance(text);
    const int width = qBound(210, textWidth + 66, 560);
    setFixedSize(width, 42);

    QWidget* host = parentWidget();
    if (!host) return;
    const QPoint target(host->width() - width - 26, host->height() - 46 - 52);
    move(target.x(), target.y() + 18);

    // Use a custom alpha property painted via QPainter::setOpacity instead of
    // QGraphicsOpacityEffect: graphics effects on children of an already
    // effect-bearing, translucent frameless window do not render on Windows.
    setAlpha(0.0);
    show();
    raise();

    auto* slide = new QPropertyAnimation(this, "pos", this);
    slide->setDuration(300);
    slide->setStartValue(pos());
    slide->setEndValue(target);
    slide->setEasingCurve(QEasingCurve::OutBack);

    auto* appear = new QPropertyAnimation(this, "alpha", this);
    appear->setDuration(240);
    appear->setStartValue(0.0);
    appear->setEndValue(1.0);

    auto* entrance = new QParallelAnimationGroup(this);
    entrance->addAnimation(slide);
    entrance->addAnimation(appear);
    entrance->start(QAbstractAnimation::DeleteWhenStopped);

    QTimer::singleShot(2400, this, [this]() {
        auto* vanish = new QPropertyAnimation(this, "alpha", this);
        vanish->setDuration(380);
        vanish->setStartValue(1.0);
        vanish->setEndValue(0.0);
        vanish->setEasingCurve(QEasingCurve::InQuad);
        connect(vanish, &QPropertyAnimation::finished, this, &QWidget::hide);
        vanish->start(QAbstractAnimation::DeleteWhenStopped);
    });
}

void Toast::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setOpacity(m_alpha);

    QPainterPath shape;
    shape.addRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 11, 11);
    painter.fillPath(shape, QColor(26, 32, 48, 240));
    painter.setPen(QColor(96, 106, 138, 190));
    painter.drawPath(shape);

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(m_bad ? QStringLiteral("#e05260") : QStringLiteral("#35c6a0")));
    painter.drawRoundedRect(QRectF(7, 12, 4, 18), 2, 2);

    const SvgIcons::Id id = m_bad ? SvgIcons::Id::Error : SvgIcons::Id::Check;
    const QPixmap icon = SvgIcons::pixmap(id,
        m_bad ? QColor(QStringLiteral("#ff8a94")) : QColor(QStringLiteral("#7ee0c0")),
        18, hidpi::dpr());
    painter.drawPixmap(19, 12, icon);

    QFont labelFont = font();
    labelFont.setPointSize(10);
    painter.setFont(labelFont);
    painter.setPen(QColor(QStringLiteral("#eef2fb")));
    painter.drawText(QRect(48, 0, width() - 60, height()),
                     Qt::AlignVCenter | Qt::AlignLeft, m_text);
}
