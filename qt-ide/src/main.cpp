#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QPixmap>
#include <QString>
#include <QTimer>

#include "MainWindow.h"
#include "config.h"

namespace {
bool hasCompiler(const QString& dir) {
    if (dir.isEmpty()) return false;
    return QFileInfo(dir + "/mtg.exe").isFile() || QFileInfo(dir + "/mtg").isFile()
        || QFileInfo(dir + "/vendor/mtg.exe").isFile();
}
} // namespace

int main(int argc, char* argv[]) {
    // --screenshot <file> renders the window once, saves it and exits.
    // Useful for automated GUI checks and documentation images.
    QString screenshotPath;
    bool demo = false;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--screenshot") && i + 1 < argc)
            screenshotPath = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--demo"))
            demo = true;
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Wei Studio"));
    app.setOrganizationName(QStringLiteral("WeiFoundation"));
    app.setApplicationVersion(QString::fromUtf8(WEI_APP_VERSION));

    QString repo = QDir(QString::fromUtf8(WEI_REPO_ROOT)).canonicalPath();
    if (repo.isEmpty()) repo = QString::fromUtf8(WEI_REPO_ROOT);
    if (!hasCompiler(repo)) {
        const QString exeDir = QCoreApplication::applicationDirPath();
        const QStringList candidates = {
            exeDir, exeDir + "/..", exeDir + "/../..", exeDir + "/../../..",
            QStringLiteral("H:/mtg")
        };
        for (const QString& candidate : candidates) {
            const QString normalized = QDir(candidate).canonicalPath();
            if (hasCompiler(normalized)) { repo = normalized; break; }
        }
    }
    if (!hasCompiler(repo)) {
        const QString picked = QFileDialog::getOpenFileName(
            nullptr, QStringLiteral("Locate mtg.exe"), QString(),
            QStringLiteral("MTG compiler (mtg.exe mtg);;All files (*)"));
        if (!picked.isEmpty()) repo = QFileInfo(picked).absolutePath();
        else QMessageBox::warning(nullptr, QStringLiteral("Wei Studio"),
            QStringLiteral("MTG compiler not found. Place mtg.exe in the repository root "
                           "or set the WEI_MTG environment variable."));
    }

    MainWindow window(repo);
    window.show();
    if (demo) {
        QTimer::singleShot(700, &app, [&window]() { window.runDemo(); });
    }
    if (!screenshotPath.isEmpty()) {
        QTimer::singleShot(demo ? 5000 : 1500, &app, [&window, &app, screenshotPath]() {
            const bool saved = window.grab().save(screenshotPath);
            if (!saved) qWarning("Wei Studio: could not save screenshot");
            app.quit();
        });
    }
    return app.exec();
}
