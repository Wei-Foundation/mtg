// Headless test for the source-level simulator used by the Debug view.
#include "Debugger.h"

#include <QCoreApplication>
#include <QSet>
#include <QString>

#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(cond, name) do { \
    if (!(cond)) { std::fprintf(stderr, "FAIL: %s\n", name); ++failures; } \
    else { std::fprintf(stderr, "PASS: %s\n", name); } \
} while (0)

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    const QString code = QStringLiteral(
        "create.mod Main::main() {\n"
        "create.int a = 1 + 2;\n"
        "create.int b = a * 3;\n"
        "do.emit::b;\n"
        "}\n"
    );

    // --- 1. stepping updates variables and current line ---
    Debugger stepper;
    stepper.loadSource(code);
    stepper.stepOver();                       // activates and runs the module header
    CHECK(stepper.isActive(), "stepOver activates debugger");
    stepper.stepOver();                       // create.int a = 1 + 2
    stepper.stepOver();                       // create.int b = a * 3
    QVector<Debugger::Variable> vars = stepper.variables();
    bool gotA = false, gotB = false;
    for (const auto& v : vars) {
        if (v.name == QStringLiteral("a")) { gotA = true; CHECK(v.value == QStringLiteral("3"), "a == 3"); }
        if (v.name == QStringLiteral("b")) { gotB = true; CHECK(v.value == QStringLiteral("9"), "b == 9"); }
    }
    CHECK(gotA && gotB, "variables table has a and b");
    CHECK(!stepper.callStack().isEmpty(), "call stack has a frame");

    // --- 2. breakpoint pauses before the target line ---
    Debugger bp;
    bp.loadSource(code);
    bp.setBreakpoints(QSet<int>{ 3 });
    bp.start();
    CHECK(bp.isActive(), "start with breakpoint stays active");
    CHECK(bp.currentLine() == 3, "paused at breakpoint line 3");
    const QStringList consoleBefore = bp.console();
    CHECK(!consoleBefore.isEmpty() && consoleBefore.last().contains(QStringLiteral("断点")),
          "console reports breakpoint hit");

    // --- 3. continuing from a breakpoint reaches the emit ---
    bp.start();
    bool emitted = false;
    for (const QString& line : bp.console())
        if (line == QStringLiteral("9")) emitted = true;
    CHECK(emitted, "continuing evaluates do.emit::b -> 9");

    // --- 4. stop while paused keeps the current line visible ---
    Debugger stopper;
    stopper.loadSource(code);
    stopper.setBreakpoints(QSet<int>{ 3 });
    stopper.start();
    CHECK(stopper.isActive() && stopper.currentLine() == 3, "paused before stop");
    stopper.stop();
    CHECK(!stopper.isActive(), "stop deactivates debugger");
    CHECK(stopper.currentLine() == 3, "current line retained after stop");

    if (failures == 0) std::fprintf(stderr, "== debugger tests: all passed ==\n");
    else std::fprintf(stderr, "== debugger tests: %d failed ==\n", failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
