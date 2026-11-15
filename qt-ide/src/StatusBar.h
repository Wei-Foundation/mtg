#pragma once

#include <QColor>
#include <QWidget>

#include "SvgIcons.h"

class QLabel;
class QPaintEvent;
class QTimer;
class QSizeGrip;

class StatusBar : public QWidget {
    Q_OBJECT
public:
    explicit StatusBar(QWidget* parent = nullptr);

    void applyTheme(bool dark, const QColor& fg, const QColor& muted, const QColor& accent);
    void setMessage(const QString& text, bool bad = false);
    void setBusy(bool busy);
    void setCompiler(const QString& text);
    void setDialect(const QString& text);
    void setTarget(const QString& text);
    void setBuildTime(qint64 ms);
    void setProblems(int count);
    void setPosition(int line, int col);
    void setDocumentInfo(int lines, int chars);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    struct Segment {
        QLabel* icon = nullptr;
        QLabel* text = nullptr;
        SvgIcons::Id id = SvgIcons::Id::Dot;
    };
    Segment makeSegment(SvgIcons::Id id, const QString& text);
    QWidget* makeSeparator();
    void refreshIcons();
    void updateStateIcon();

    Segment m_buildTime;
    Segment m_problems;
    Segment m_target;
    Segment m_dialect;
    Segment m_compiler;
    Segment m_position;
    Segment m_lines;
    Segment m_encoding;
    QLabel* m_stateIcon = nullptr;
    QLabel* m_stateText = nullptr;
    QTimer* m_spinTimer = nullptr;
    QSizeGrip* m_grip = nullptr;

    bool m_dark = false;
    bool m_busy = false;
    bool m_bad = false;
    int m_phase = 0;
    QColor m_fg;
    QColor m_muted;
    QColor m_accent;
};
