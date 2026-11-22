#pragma once

#include <QWidget>

class QLabel;
class QPaintEvent;

// VS Code style status bar: 22px, flat, blue. No icons, no effects.
class StatusBar : public QWidget {
    Q_OBJECT
public:
    explicit StatusBar(QWidget* parent = nullptr);

    void setMessage(const QString& text, bool bad = false);
    void setBusy(bool busy);
    void setCompiler(const QString& text);
    void setDialect(const QString& text);
    void setTarget(const QString& text);
    void setBuildTime(qint64 ms);
    void setProblems(int errors, int warnings);
    void setPosition(int line, int col);
    void setDocumentInfo(int lines, int chars);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QLabel* addField(const QString& text, int stretch = 0);

    QLabel* m_build = nullptr;
    QLabel* m_problems = nullptr;
    QLabel* m_target = nullptr;
    QLabel* m_dialect = nullptr;
    QLabel* m_compiler = nullptr;
    QLabel* m_position = nullptr;
    QLabel* m_lines = nullptr;
    QLabel* m_encoding = nullptr;
    QLabel* m_message = nullptr;

    int m_errors = 0;
    int m_warnings = 0;
    bool m_bad = false;
};
