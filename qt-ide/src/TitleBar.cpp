#include "TitleBar.h"

#include <QColor>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QWindow>

TitleBar::TitleBar(QWidget* parent) : QWidget(parent) {
    setFixedHeight(30);
    setObjectName(QStringLiteral("TitleBar"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 0, 0, 0);
    layout->setSpacing(10);

    m_menuButton = makeButton(QStringLiteral("☰"), QStringLiteral("菜单"));
    layout->addWidget(m_menuButton);

    m_title = new QLabel(QStringLiteral("BlockFlow"), this);
    m_title->setObjectName(QStringLiteral("TitleText"));
    layout->addWidget(m_title);

    m_doc = new QLabel(QStringLiteral("未打开文件"), this);
    m_doc->setObjectName(QStringLiteral("TitleDoc"));
    layout->addWidget(m_doc, 1);

    m_minButton = makeButton(QStringLiteral("─"), QStringLiteral("最小化"));
    m_maxButton = makeButton(QStringLiteral("□"), QStringLiteral("最大化"));
    m_closeButton = makeButton(QStringLiteral("✕"), QStringLiteral("关闭"));
    layout->addWidget(m_minButton);
    layout->addWidget(m_maxButton);
    layout->addWidget(m_closeButton);

    m_menu = new QMenu(m_menuButton);
    m_menuButton->setMenu(m_menu);
    connect(m_minButton, &QPushButton::clicked, this, &TitleBar::minimizeRequested);
    connect(m_maxButton, &QPushButton::clicked, this, &TitleBar::maximizeRequested);
    connect(m_closeButton, &QPushButton::clicked, this, &TitleBar::closeRequested);

    applyTheme(true, QColor("#cccccc"), QColor("#9d9d9d"), QColor("#007acc"));
}

QPushButton* TitleBar::makeButton(const QString& glyph, const QString& tooltip) {
    auto* button = new QPushButton(glyph, this);
    button->setObjectName(QStringLiteral("WinButton"));
    button->setFixedSize(30, 30);
    button->setCursor(Qt::PointingHandCursor);
    button->setToolTip(tooltip);
    return button;
}

QMenu* TitleBar::menu() const { return m_menu; }

void TitleBar::setDocument(const QString& name) {
    m_doc->setText(name.isEmpty() ? QStringLiteral("未打开文件") : name);
}

void TitleBar::setMaximized(bool maximized) {
    m_maximized = maximized;
    m_maxButton->setText(maximized ? QStringLiteral("❐") : QStringLiteral("□"));
    m_maxButton->setToolTip(maximized ? QStringLiteral("还原") : QStringLiteral("最大化"));
}

void TitleBar::applyTheme(bool dark, const QColor&, const QColor& muted, const QColor&) {
    m_dark = dark;
    const QString text = QStringLiteral("color:%1;font-size:12px;")
                             .arg(dark ? QStringLiteral("#cccccc") : QStringLiteral("#424242"));
    m_title->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(
        dark ? QStringLiteral("#cccccc") : QStringLiteral("#424242")));
    m_doc->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(muted.name()));
    Q_UNUSED(text);
    update();
}

void TitleBar::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), QColor(m_dark ? "#3c3c3c" : "#dddddd"));
}

void TitleBar::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) { QWidget::mousePressEvent(event); return; }
    QWidget* child = childAt(event->pos());
    if (child && qobject_cast<QPushButton*>(child)) { QWidget::mousePressEvent(event); return; }
    if (QWindow* handle = window() ? window()->windowHandle() : nullptr) {
        if (handle->startSystemMove()) return;
    }
    m_dragging = true;
    m_dragOrigin = event->globalPosition().toPoint() - window()->pos();
}

void TitleBar::mouseMoveEvent(QMouseEvent* event) {
    if (m_dragging && (event->buttons() & Qt::LeftButton) && window())
        window()->move(event->globalPosition().toPoint() - m_dragOrigin);
    else
        QWidget::mouseMoveEvent(event);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent* event) {
    QWidget* child = childAt(event->pos());
    if (child && qobject_cast<QPushButton*>(child)) { QWidget::mouseDoubleClickEvent(event); return; }
    emit maximizeRequested();
}
