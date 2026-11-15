#include "TitleBar.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QWindow>

#include "SvgIcons.h"

TitleBar::TitleBar(QWidget* parent)
    : QWidget(parent) {
    setFixedHeight(48);
    setObjectName(QStringLiteral("TitleBar"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 0, 6, 0);
    layout->setSpacing(8);

    m_logo = new QLabel(this);
    m_logo->setFixedSize(28, 28);
    m_logo->setPixmap(SvgIcons::render(SvgIcons::logoDocument(), 28, 2.0));
    m_logo->setScaledContents(false);
    layout->addWidget(m_logo);

    m_title = new QLabel(QStringLiteral("Wei Studio"), this);
    m_title->setObjectName(QStringLiteral("TitleText"));
    layout->addWidget(m_title);

    m_version = new QLabel(QStringLiteral("v1.0"), this);
    m_version->setObjectName(QStringLiteral("TitleVersion"));
    layout->addWidget(m_version);

    layout->addStretch(1);

    m_docIcon = new QLabel(this);
    m_docIcon->setFixedSize(14, 14);
    layout->addWidget(m_docIcon);
    m_doc = new QLabel(QStringLiteral("未打开文件"), this);
    m_doc->setObjectName(QStringLiteral("TitleDoc"));
    layout->addWidget(m_doc);
    layout->addStretch(1);

    m_menuButton = makeButton(QStringLiteral("TitleButton"), QStringLiteral("菜单"));
    m_minButton = makeButton(QStringLiteral("TitleButton"), QStringLiteral("最小化"));
    m_maxButton = makeButton(QStringLiteral("TitleButton"), QStringLiteral("最大化"));
    m_closeButton = makeButton(QStringLiteral("CloseButton"), QStringLiteral("关闭"));
    layout->addWidget(m_menuButton);
    layout->addWidget(m_minButton);
    layout->addWidget(m_maxButton);
    layout->addWidget(m_closeButton);

    m_menu = new QMenu(m_menuButton);
    m_menuButton->setMenu(m_menu);
    connect(m_minButton, &QPushButton::clicked, this, &TitleBar::minimizeRequested);
    connect(m_maxButton, &QPushButton::clicked, this, &TitleBar::maximizeRequested);
    connect(m_closeButton, &QPushButton::clicked, this, &TitleBar::closeRequested);

    applyTheme(false, QColor("#1c2333"), QColor("#69738a"), QColor("#5b57d6"));
}

QPushButton* TitleBar::makeButton(const QString& objectName, const QString& tooltip) {
    auto* button = new QPushButton(this);
    button->setObjectName(objectName);
    button->setFixedSize(30, 30);
    button->setIconSize(QSize(16, 16));
    button->setFlat(true);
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
    m_maxButton->setToolTip(maximized ? QStringLiteral("还原") : QStringLiteral("最大化"));
    refreshIcons();
}

void TitleBar::applyTheme(bool dark, const QColor& fg, const QColor& muted, const QColor& accent) {
    m_dark = dark;
    m_fg = fg;
    m_muted = muted;
    m_accent = accent;
    m_title->setStyleSheet(QStringLiteral("color:%1;font-weight:700;font-size:14px;letter-spacing:.3px;")
                           .arg(fg.name()));
    m_version->setStyleSheet(QStringLiteral("color:%1;font-size:10px;padding:1px 6px;border:1px solid %2;border-radius:8px;")
                             .arg(muted.name(), dark ? QStringLiteral("#3a4458") : QStringLiteral("#e3e7f0")));
    m_doc->setStyleSheet(QStringLiteral("color:%1;font-size:11px;font-family:Consolas,monospace;").arg(muted.name()));
    refreshIcons();
    update();
}

void TitleBar::refreshIcons() {
    m_docIcon->setPixmap(SvgIcons::pixmap(SvgIcons::Id::Folder, m_muted, 14, 2.0));
    m_menuButton->setIcon(SvgIcons::icon(SvgIcons::Id::Menu, m_fg, 16));
    m_minButton->setIcon(SvgIcons::icon(SvgIcons::Id::Minimize, m_fg, 16));
    m_maxButton->setIcon(SvgIcons::icon(m_maximized ? SvgIcons::Id::Restore : SvgIcons::Id::Maximize, m_fg, 16));
    m_closeButton->setIcon(SvgIcons::icon(SvgIcons::Id::Close, QColor("#e05260"), 16));
}

void TitleBar::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient gradient(0, 0, width(), height());
    if (m_dark) {
        gradient.setColorAt(0, QColor("#1b202b"));
        gradient.setColorAt(0.6, QColor("#222a3a"));
        gradient.setColorAt(1, QColor("#2b2750"));
    } else {
        gradient.setColorAt(0, QColor("#ffffff"));
        gradient.setColorAt(0.6, QColor("#fbfaff"));
        gradient.setColorAt(1, QColor("#f0efff"));
    }
    painter.fillRect(rect(), gradient);

    QLinearGradient top(0, 0, width(), 0);
    top.setColorAt(0, m_accent);
    top.setColorAt(0.55, QColor(m_dark ? "#58cfb7" : "#35b9c6"));
    top.setColorAt(1, QColor(0, 0, 0, 0));
    painter.fillRect(QRect(0, 0, width(), 2), top);

    painter.setPen(QColor(m_dark ? "#2c3444" : "#e7e6f2"));
    painter.drawLine(0, height() - 1, width(), height() - 1);
}

void TitleBar::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) { QWidget::mousePressEvent(event); return; }
    QWidget* child = childAt(event->pos());
    if (child && qobject_cast<QPushButton*>(child)) {
        QWidget::mousePressEvent(event);
        return;
    }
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
