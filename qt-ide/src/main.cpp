#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QPixmap>
#include <QScreen>
#include <QSettings>
#include <QString>
#include <QTimer>

#include "MainWindow.h"
#include "HiDPI.h"
#include "config.h"

namespace {
bool hasCompiler(const QString& dir) {
    if (dir.isEmpty()) return false;
    return QFileInfo(dir + "/mtg.exe").isFile() || QFileInfo(dir + "/mtg").isFile()
        || QFileInfo(dir + "/vendor/mtg.exe").isFile();
}

// Locate the compiler without ever blocking the user with a modal dialog.
// Priority: the copy bundled next to this exe (self-contained install) ->
// saved preference -> environment -> baked dev path -> exe parents.
QString findCompilerRoot(const QString& baked) {
    const QString exeDir = QCoreApplication::applicationDirPath();

    // A real install ships mtg.exe beside BlockFlow.exe. Prefer it so the
    // installed build never depends on a development checkout.
    if (hasCompiler(exeDir)) return exeDir;

    QSettings settings(QStringLiteral("BlockFlow"), QStringLiteral("BlockFlow"));
    const QString saved = settings.value(QStringLiteral("compilerRoot")).toString();
    if (!saved.isEmpty() && hasCompiler(saved)) return saved;

    const QByteArray env = qgetenv("WEI_MTG");
    if (!env.isEmpty()) {
        const QString path = QDir(QString::fromUtf8(env)).canonicalPath();
        if (hasCompiler(path)) return path;
        const QString parent = QFileInfo(QString::fromUtf8(env)).absolutePath();
        if (hasCompiler(parent)) return parent;
    }

    if (hasCompiler(baked)) return baked;

    const QStringList candidates = {
        exeDir + "/..", exeDir + "/../..", exeDir + "/../../..",
        QStringLiteral("H:/mtg")
    };
    for (const QString& candidate : candidates) {
        const QString normalized = QDir(candidate).canonicalPath();
        if (hasCompiler(normalized)) return normalized;
    }

    // Nothing found: return the baked path. The IDE still opens normally and
    // reports "compiler unavailable" in the status bar — no dialogs, ever.
    return baked;
}
} // namespace

int main(int argc, char* argv[]) {
    // --screenshot <file> renders the window once, saves it and exits.
    // Useful for automated GUI checks and documentation images.
    QString screenshotPath;
    bool demo = false;
    bool windowed = false;
    int darkMode = -1;
    int bottomTab = -1;
    int sideTab = -1;
    int forcedDpr = 0;   // 150 => QT_SCALE_FACTOR=1.5, 0 => follow the system
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--screenshot") && i + 1 < argc)
            screenshotPath = QString::fromLocal8Bit(argv[++i]);
        else if (arg == QStringLiteral("--demo"))
            demo = true;
        else if (arg == QStringLiteral("--windowed"))
            windowed = true;
        else if (arg == QStringLiteral("--dark"))
            darkMode = 1;
        else if (arg == QStringLiteral("--light"))
            darkMode = 0;
        else if (arg == QStringLiteral("--tab") && i + 1 < argc)
            bottomTab = QString::fromLocal8Bit(argv[++i]).toInt();
        else if (arg == QStringLiteral("--side") && i + 1 < argc)
            sideTab = QString::fromLocal8Bit(argv[++i]).toInt();
        else if (arg == QStringLiteral("--dpr") && i + 1 < argc) {
            bool ok = false;
            const double value = QString::fromLocal8Bit(argv[++i]).toDouble(&ok);
            if (ok && value > 0.0)
                forcedDpr = value <= 4.0 ? static_cast<int>(value * 100.0 + 0.5)
                                         : static_cast<int>(value + 0.5);
        }
    }

    // Must run before QApplication is constructed.
    hidpi::configure(forcedDpr);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("BlockFlow"));
    app.setOrganizationName(QStringLiteral("BlockFlow"));
    app.setApplicationVersion(QString::fromUtf8(WEI_APP_VERSION));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/appicon.ico")));

    QString repo = QDir(QString::fromUtf8(WEI_REPO_ROOT)).canonicalPath();
    if (repo.isEmpty()) repo = QString::fromUtf8(WEI_REPO_ROOT);
    repo = findCompilerRoot(repo);

    MainWindow window(repo);
    window.show();
    if (windowed) window.showNormal();
    window.raise();
    window.activateWindow();
    window.configureDemo(darkMode, bottomTab, sideTab);
    if (demo) {
        QTimer::singleShot(700, &app, [&window]() { window.runDemo(); });
    }
    if (!screenshotPath.isEmpty()) {
        const int shotDelay = demo ? 5000 : 1500;
        QTimer::singleShot(shotDelay, &app, [&window, &app, screenshotPath]() {
            // QWidget::grab() is safe for translucent frameless windows;
            // QScreen::grabWindow(winId()) crashes with layered windows on Windows.
            const QPixmap shot = window.grab();
            if (!shot.save(screenshotPath)) qWarning("BlockFlow: could not save screenshot");
            app.quit();
        });
    }
    return app.exec();
}
