#pragma once

#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

// Source-level debugger for the Wei language.
//
// mtg is a native AOT compiler and exposes no interpreter/debug protocol, so
// this is an honest *source-level simulator*: it walks the source lines, keeps
// a variable table, evaluates integer expressions and reports breakpoints.
// It is presented as "源码级模拟调试" in the UI rather than pretending to be a
// machine-level debugger.
class Debugger : public QObject {
    Q_OBJECT
public:
    struct Variable {
        QString name;
        QString value;
    };

    explicit Debugger(QObject* parent = nullptr);

    void loadSource(const QString& code);
    void setBreakpoints(const QSet<int>& lines) { m_breakpoints = lines; }
    QSet<int> breakpoints() const { return m_breakpoints; }

    bool isActive() const { return m_active; }
    int currentLine() const { return m_currentLine; }
    QVector<Variable> variables() const;
    QStringList callStack() const;
    const QStringList& console() const { return m_console; }

public slots:
    void start();        // F5  - run until next breakpoint / end
    void stepOver();     // F10 - advance one source line
    void stepInto();     // F11 - same as step-over in this simulator
    void stepOut();      // Shift+F11 - run to end of current frame
    void stop();
    void reset();

signals:
    void lineChanged(int line);
    void stateChanged(bool active);
    void updated();                 // variables / call stack / console
    void output(const QString& text);
    void stopped(const QString& reason);

private:
    void executeLine();
    void appendConsole(const QString& text);
    long long eval(const QString& expr, bool* ok) const;

    QStringList m_lines;
    QSet<int> m_breakpoints;
    QMap<QString, long long> m_vars;
    QStringList m_console;
    QStringList m_stack;
    int m_pc = -1;
    int m_currentLine = 0;
    bool m_active = false;
};
