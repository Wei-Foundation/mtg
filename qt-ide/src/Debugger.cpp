#include "Debugger.h"

#include <QMap>
#include <QStack>
#include <QString>

#include <cctype>

namespace {

// Minimal recursive-descent evaluator for Wei integer expressions.
class Expr {
public:
    Expr(const QString& text, const QMap<QString, long long>& vars)
        : m_s(text), m_vars(vars) {}

    long long parse(bool* ok) {
        m_pos = 0;
        m_ok = true;
        skip();
        const long long value = add();
        skip();
        if (m_pos != m_s.size()) m_ok = false;
        if (ok) *ok = m_ok;
        return value;
    }

private:
    void skip() { while (m_pos < m_s.size() && m_s.at(m_pos).isSpace()) ++m_pos; }
    bool eat(QChar c) {
        skip();
        if (m_pos < m_s.size() && m_s.at(m_pos) == c) { ++m_pos; return true; }
        return false;
    }

    long long add() {
        long long v = mul();
        for (;;) {
            skip();
            if (m_pos >= m_s.size()) break;
            const QChar c = m_s.at(m_pos);
            if (c == QLatin1Char('+') || c == QLatin1Char('-')) {
                ++m_pos;
                const long long rhs = mul();
                v = (c == QLatin1Char('+')) ? v + rhs : v - rhs;
            } else break;
        }
        return v;
    }

    long long mul() {
        long long v = unary();
        for (;;) {
            skip();
            if (m_pos >= m_s.size()) break;
            const QChar c = m_s.at(m_pos);
            if (c == QLatin1Char('*') || c == QLatin1Char('/') || c == QLatin1Char('%')) {
                ++m_pos;
                const long long rhs = unary();
                if (c == QLatin1Char('*')) v *= rhs;
                else if (rhs != 0) v = (c == QLatin1Char('/')) ? v / rhs : v % rhs;
                else m_ok = false;
            } else break;
        }
        return v;
    }

    long long unary() {
        if (eat(QLatin1Char('-'))) return -unary();
        if (eat(QLatin1Char('+'))) return unary();
        return primary();
    }

    long long primary() {
        if (eat(QLatin1Char('('))) {
            const long long v = add();
            eat(QLatin1Char(')'));
            return v;
        }
        skip();
        int start = m_pos;
        while (m_pos < m_s.size() &&
               (m_s.at(m_pos).isLetterOrNumber() ||
                m_s.at(m_pos) == QLatin1Char('_') ||
                m_s.at(m_pos) == QLatin1Char(':'))) ++m_pos;
        if (start == m_pos) { m_ok = false; return 0; }
        const QString token = m_s.mid(start, m_pos - start);
        if (m_vars.contains(token)) return m_vars.value(token);
        bool ok = false;
        const long long value = token.toLongLong(&ok);
        if (!ok) m_ok = false;
        return value;
    }

    const QString& m_s;
    const QMap<QString, long long>& m_vars;
    int m_pos = 0;
    bool m_ok = true;
};

QString stripComment(const QString& line) {
    const int p = line.indexOf(QLatin1String("//"));
    return p >= 0 ? line.left(p).trimmed() : line.trimmed();
}

} // namespace

Debugger::Debugger(QObject* parent) : QObject(parent) {}

void Debugger::loadSource(const QString& code) {
    reset();
    m_lines = code.split(QLatin1Char('\n'));
}

QVector<Debugger::Variable> Debugger::variables() const {
    QVector<Variable> result;
    for (auto it = m_vars.constBegin(); it != m_vars.constEnd(); ++it) {
        Variable v;
        v.name = it.key();
        v.value = QString::number(it.value());
        result.append(v);
    }
    return result;
}

QStringList Debugger::callStack() const { return m_stack; }

long long Debugger::eval(const QString& expr, bool* ok) const {
    return Expr(expr, m_vars).parse(ok);
}

void Debugger::appendConsole(const QString& text) {
    m_console.append(text);
    if (m_console.size() > 500) m_console.removeFirst();
    emit output(text);
}

void Debugger::reset() {
    const bool wasActive = m_active;
    m_active = false;
    m_pc = -1;
    m_currentLine = 0;
    m_vars.clear();
    m_console.clear();
    m_stack.clear();
    // Loading a fresh source must not look like "the user stopped a session"
    // when no session was ever running.
    if (wasActive) emit stateChanged(false);
    emit lineChanged(0);
    emit updated();
}

void Debugger::start() {
    if (m_lines.isEmpty()) return;
    if (!m_active) {
        m_active = true;
        m_pc = 0;
        m_vars.clear();
        m_console.clear();
        m_stack.clear();
        emit stateChanged(true);
        appendConsole(QStringLiteral("[debug] 源码级模拟调试已启动"));
    } else {
        // Resuming from a breakpoint: the current line has NOT been executed
        // yet. Execute it first, otherwise the same breakpoint would be hit
        // again immediately and "continue" would never make progress.
        if (m_pc >= 0 && m_pc < m_lines.size()) {
            executeLine();
            if (!m_active) return;
        }
    }
    const int count = m_lines.size();
    int guard = 0;
    while (m_pc >= 0 && m_pc < count && guard++ < 10000) {
        const int lineNo = m_pc + 1;
        if (m_pc > 0 && m_breakpoints.contains(lineNo)) {
            m_currentLine = lineNo;
            emit lineChanged(m_currentLine);
            appendConsole(QStringLiteral("[breakpoint] 命中断点 行 %1").arg(lineNo));
            emit updated();
            return;
        }
        executeLine();
        if (!m_active) break;
    }
}

void Debugger::stepOver() {
    if (m_lines.isEmpty()) return;
    if (!m_active) {
        m_active = true;
        m_pc = 0;
        m_vars.clear();
        m_console.clear();
        m_stack.clear();
        emit stateChanged(true);
        appendConsole(QStringLiteral("[debug] 源码级模拟调试已启动"));
    }
    const int count = m_lines.size();
    int guard = 0;
    while (m_pc >= 0 && m_pc < count && guard++ < 10000) {
        executeLine();
        if (!m_active) break;
        // Stop after executing one meaningful line.
        const QString t = stripComment(m_lines.value(qMax(0, m_pc - 1)));
        if (!t.isEmpty() && t != QLatin1String("{") && t != QLatin1String("}")) break;
    }
    emit updated();
}

void Debugger::stepInto() { stepOver(); }

void Debugger::stepOut() {
    if (!m_active) return;
    const int count = m_lines.size();
    int guard = 0;
    while (m_pc >= 0 && m_pc < count && guard++ < 10000) {
        const QString t = stripComment(m_lines.value(m_pc));
        if (t.startsWith(QLatin1String("return"))) { executeLine(); break; }
        if (m_pc > 0 && m_breakpoints.contains(m_pc + 1)) break;
        executeLine();
        if (!m_active) break;
    }
    emit updated();
}

void Debugger::stop() {
    if (!m_active) return;
    m_active = false;
    appendConsole(QStringLiteral("[debug] 已停止"));
    emit stateChanged(false);
    emit stopped(QStringLiteral("用户停止"));
    emit updated();
}

void Debugger::executeLine() {
    if (m_pc < 0 || m_pc >= m_lines.size()) {
        m_active = false;
        m_currentLine = 0;
        emit stateChanged(false);
        emit lineChanged(0);
        appendConsole(QStringLiteral("[debug] 执行结束"));
        emit stopped(QStringLiteral("执行结束"));
        return;
    }

    const int lineNo = m_pc + 1;
    const QString raw = m_lines.at(m_pc);
    const QString t = stripComment(raw);
    ++m_pc;

    if (t.isEmpty()) return;
    if (t == QLatin1String("{") || t == QLatin1String("}")) return;

    m_currentLine = lineNo;
    emit lineChanged(lineNo);

    // Function / module declaration: record frame.
    if (t.startsWith(QLatin1String("create.mod")) || t.startsWith(QLatin1String("create.fn"))) {
        int a = t.indexOf(QLatin1String("::"));
        QString name = t.mid(a + 2).split(QLatin1Char('(')).value(0).trimmed();
        if (name.isEmpty()) name = QStringLiteral("main");
        m_stack.clear();
        m_stack.prepend(name);
        appendConsole(QStringLiteral("[frame] %1  (行 %2)").arg(name).arg(lineNo));
        return;
    }

    // Variable declaration: create.int a = expr; / create.<type> a = expr;
    if (t.startsWith(QLatin1String("create."))) {
        const int eq = t.indexOf(QLatin1Char('='));
        if (eq > 0) {
            QString lhs = t.left(eq).trimmed();
            const QStringList words = lhs.split(QLatin1Char(' '));
            const QString name = words.isEmpty() ? QString() : words.last();
            const QString expr = t.mid(eq + 1).trimmed().chopped(1);
            bool ok = false;
            const long long value = eval(expr, &ok);
            if (!name.isEmpty() && ok) {
                m_vars[name] = value;
                appendConsole(QStringLiteral("%1 = %2").arg(name).arg(value));
            }
        }
        return;
    }

    // Assignment: name = expr;  (but not comparisons / for headers)
    if (!t.startsWith(QLatin1String("for")) && !t.startsWith(QLatin1String("if")) &&
        t.contains(QLatin1Char('=')) && !t.contains(QLatin1String("==")) &&
        !t.contains(QLatin1String("<=")) && !t.contains(QLatin1String(">="))) {
        const int eq = t.indexOf(QLatin1Char('='));
        const QString name = t.left(eq).trimmed();
        QString expr = t.mid(eq + 1).trimmed();
        if (expr.endsWith(QLatin1Char(';'))) expr.chop(1);
        bool ok = false;
        const long long value = eval(expr, &ok);
        if (m_vars.contains(name) && ok) {
            m_vars[name] = value;
            appendConsole(QStringLiteral("%1 = %2").arg(name).arg(value));
        }
        return;
    }

    // for <i = 0>; ...: initialise loop variable when present
    if (t.startsWith(QLatin1String("for"))) {
        const int a = t.indexOf(QLatin1Char('<'));
        const int b = t.indexOf(QLatin1Char('>'));
        if (a >= 0 && b > a) {
            const QString init = t.mid(a + 1, b - a - 1).trimmed();
            const int eq = init.indexOf(QLatin1Char('='));
            if (eq > 0) {
                const QString name = init.left(eq).trimmed();
                bool ok = false;
                const long long value = eval(init.mid(eq + 1).trimmed(), &ok);
                if (ok) m_vars[name] = value;
            } else if (!init.isEmpty()) {
                m_vars[init] = 0;
            }
        }
        appendConsole(QStringLiteral("[loop] %1").arg(t));
        return;
    }

    // Emit: do.emit::expr;
    if (t.startsWith(QLatin1String("do.emit"))) {
        const int p = t.indexOf(QLatin1String("::"));
        if (p >= 0) {
            QString expr = t.mid(p + 2).trimmed();
            if (expr.endsWith(QLatin1Char(';'))) expr.chop(1);
            if (expr.startsWith(QLatin1Char('"'))) {
                QString text = expr.mid(1, qMax(0, expr.lastIndexOf(QLatin1Char('"')) - 1));
                appendConsole(text);
            } else {
                bool ok = false;
                const long long value = eval(expr, &ok);
                appendConsole(ok ? QString::number(value) : expr);
            }
        }
        return;
    }

    if (t.startsWith(QLatin1String("return"))) {
        const QString expr = t.mid(7).trimmed();
        bool ok = false;
        const long long value = eval(expr, &ok);
        if (ok) appendConsole(QStringLiteral("[return] %1").arg(value));
        m_stack.clear();
        m_active = false;
        emit stateChanged(false);
        emit stopped(QStringLiteral("函数返回"));
        return;
    }

    appendConsole(t);
}
