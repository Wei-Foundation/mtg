#pragma once

#include <QWidget>

#include <functional>

class QPaintEvent;
class QString;

// Independent UI animations, kept out of the compiler/build logic.
namespace ui {

// Subtle fade + scale when the main window first appears.
void windowEntrance(QWidget* window);

// Cross-fade the whole window while a theme swap callback runs at the midpoint.
void themeCrossfade(QWidget* window, const std::function<void()>& swap);

// Fade a newly activated tab/page in (used by side & bottom tab widgets).
void fadeInWidget(QWidget* widget);

// Tiny "pop" on an abstract button after it is pressed.
void pulseWidget(QWidget* widget);

} // namespace ui

// A self-contained, animated status toast. It slides up from the bottom-right
// corner of its host, holds briefly, then fades away. No dependency on the
// compiler or on any particular status bar implementation.
class Toast : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal alpha READ alpha WRITE setAlpha)
public:
    explicit Toast(QWidget* host);

    void showMessage(const QString& text, bool bad = false);

    qreal alpha() const { return m_alpha; }
    void setAlpha(qreal value) { m_alpha = value; update(); }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_text;
    bool m_bad = false;
    qreal m_alpha = 1.0;
};
