#pragma once

#include <QWidget>

class QLabel;
class QMenu;
class QMouseEvent;
class QPaintEvent;
class QPushButton;

// VS Code style title bar: flat #3c3c3c, square window buttons, no logo.
class TitleBar : public QWidget {
    Q_OBJECT
public:
    explicit TitleBar(QWidget* parent = nullptr);

    void setDocument(const QString& name);
    void setMaximized(bool maximized);
    void applyTheme(bool dark, const QColor& fg, const QColor& muted, const QColor& accent);
    QMenu* menu() const;

signals:
    void minimizeRequested();
    void maximizeRequested();
    void closeRequested();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    QPushButton* makeButton(const QString& glyph, const QString& tooltip);

    QLabel* m_title = nullptr;
    QLabel* m_doc = nullptr;
    QPushButton* m_menuButton = nullptr;
    QPushButton* m_minButton = nullptr;
    QPushButton* m_maxButton = nullptr;
    QPushButton* m_closeButton = nullptr;
    QMenu* m_menu = nullptr;

    bool m_dark = true;
    bool m_maximized = false;
    bool m_dragging = false;
    QPoint m_dragOrigin;
};
