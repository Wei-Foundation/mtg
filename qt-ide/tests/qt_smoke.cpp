// Headless smoke test: exercises Compiler (QProcess -> mtg.exe -> generated exe)
// without opening a window. Build target: BlockFlowSmoke.
#include <QCoreApplication>
#include <QFile>
#include <QTimer>
#include <QVector>
#include <iostream>

#include "Compiler.h"
#include "config.h"

static QString readSource(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(file.readAll());
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    Compiler compiler;
    const QString repo = QString::fromUtf8(WEI_REPO_ROOT);
    if (!compiler.configure(repo)) {
        std::cout << "FAIL: compiler not configured\n";
        return 1;
    }
    std::cout << "MTG: " << compiler.version().toStdString() << "\n";
    std::cout << "codes=" << compiler.codes().size()
              << " examples=" << compiler.examples().size() << "\n";

    QVector<BuildRequest> queue;
    const QString ex = repo + "/doc/wei-examples/";

    BuildRequest hello;
    hello.filename = "hello.wei";
    hello.code = readSource(ex + "hello.wei");
    hello.dialect = wei::Dialect::Wei27;
    hello.mode = 1;
    hello.flags = { "--verbose" };
    queue << hello;

    BuildRequest bad;
    bad.filename = "e0277.wei";
    bad.code = readSource(repo + "/tests/rustplus/e0277.wei");
    bad.mode = 0;
    queue << bad;

    BuildRequest zh;
    zh.filename = "zh_hello.wei";
    zh.code = readSource(ex + "zh_hello.wei");
    zh.dialect = wei::Dialect::Chinese;
    zh.mode = 3;
    zh.hasExpected = true;
    zh.expected = QString::fromUtf8("你好，维语言！\n3");
    zh.expectedExit = 0;
    queue << zh;

    BuildRequest wy;
    wy.filename = "wy_hello.wei";
    wy.code = readSource(ex + "wy_hello.wei");
    wy.dialect = wei::Dialect::Classical;
    wy.mode = 3;
    wy.hasExpected = true;
    wy.expected = "10";
    wy.expectedExit = 0;
    queue << wy;

    BuildRequest input;
    input.filename = "input.wei";
    input.code = readSource(ex + "input.wei");
    input.mode = 3;
    input.stdinText = "41\n";
    input.hasExpected = true;
    input.expected = "42";
    input.expectedExit = 0;
    queue << input;

    int index = 0;
    int failures = 0;
    QObject::connect(&compiler, &Compiler::buildFinished, [&]() {
        const BuildResult r = compiler.lastResult();
        const QString name = queue.at(index).filename;
        std::cout << "[" << (index + 1) << "/" << queue.size() << "] " << name.toStdString()
                  << " buildOk=" << r.ok << " exit=" << r.exitCode
                  << " ms=" << r.buildMs
                  << " diags=" << r.diagnostics.size();
        bool ok = true;
        if (index == 0) {
            std::cout << " out='" << r.runStdout.trimmed().toStdString() << "'";
            ok = r.ok && r.hasRun && r.runStdout.trimmed() == "Hello, World!";
        } else if (index == 1) {
            bool found = false;
            for (const auto& d : r.diagnostics)
                if (d.code == "E0277" && d.line == 7) found = true;
            std::cout << " E0277@7=" << found;
            ok = !r.ok && found;
        } else {
            std::cout << " match=" << r.match << " out='" << r.runStdout.trimmed().toStdString() << "'";
            ok = r.ok && r.hasRun && r.match;
        }
        std::cout << " => " << (ok ? "PASS" : "FAIL") << "\n";
        if (!ok) ++failures;
        ++index;
        if (index < queue.size()) compiler.build(queue.at(index));
        else app.exit(failures ? 1 : 0);
    });

    QTimer::singleShot(0, &app, [&]() { compiler.build(queue.first()); });
    QTimer::singleShot(90000, &app, [&]() {
        std::cout << "FAIL: timeout\n";
        app.exit(1);
    });
    return app.exec();
}
