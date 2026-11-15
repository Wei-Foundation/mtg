#include "Compiler.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>

namespace {
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
QString utf8(const QByteArray& bytes) { return QString::fromUtf8(bytes); }
std::string stdUtf8(const QString& s) {
    const QByteArray b = s.toUtf8();
    return std::string(b.constData(), static_cast<size_t>(b.size()));
}
QString fromCore(const std::string& s) {
    return QString::fromUtf8(s.data(), static_cast<int>(s.size()));
}
} // namespace

Compiler::Compiler(QObject* parent)
    : QObject(parent) {
    m_timeout = new QTimer(this);
    m_timeout->setSingleShot(true);
    connect(m_timeout, &QTimer::timeout, this, [this]() {
        if (m_process && m_process->state() != QProcess::NotRunning) {
            m_result.runTimedOut = true;
            m_process->kill();
        }
    });
}

bool Compiler::configure(const QString& repoRoot) {
    m_repoRoot = QDir(repoRoot).canonicalPath();
    if (m_repoRoot.isEmpty()) m_repoRoot = repoRoot;

    QStringList candidates;
    const QString fromEnv = QString::fromLocal8Bit(qgetenv("WEI_MTG"));
    if (!fromEnv.isEmpty()) candidates << fromEnv;
    candidates << m_repoRoot + "/mtg.exe" << m_repoRoot + "/vendor/mtg.exe"
               << m_repoRoot + "/mtg";
    const QString appDir = QCoreApplication::applicationDirPath();
    candidates << appDir + "/mtg.exe" << appDir + "/../mtg.exe"
               << appDir + "/../../mtg.exe" << appDir + "/../../../mtg.exe";
    for (const QString& c : candidates) {
        const QFileInfo info(c);
        if (info.exists() && info.isFile()) { m_mtg = info.absoluteFilePath(); break; }
    }
    if (m_mtg.isEmpty()) return false;

    m_workspace = m_repoRoot + "/ide/workspace";
    QDir().mkpath(m_workspace);
    QDir().mkpath(m_workspace + "/.norm");
    m_examplesDir = m_repoRoot + "/doc/wei-examples";

    const QStringList versionLines = runSync({ QStringLiteral("--version") }).split('\n');
    m_version = versionLines.isEmpty() ? QString() : versionLines.first().trimmed();
    m_pipeline = runSync({ QStringLiteral("--pipeline") });
    m_codes = parseCodes(runSync({ QStringLiteral("--list-codes") }));
    m_examples = loadExamples();
    return true;
}

QProcessEnvironment Compiler::processEnv() const {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("NO_COLOR"), QStringLiteral("1"));
#ifdef Q_OS_WIN
    // Qt ships its own MinGW runtime DLLs. If G:/Qt/.../mingw_64/bin is on PATH,
    // mtg.exe picks up libstdc++-6.dll from there and fails with 0xC0000139
    // (entry point not found). Drop Qt bin paths for every child process.
    const QStringList parts = env.value(QStringLiteral("PATH"))
        .split(QLatin1Char(';'), Qt::SkipEmptyParts);
    QStringList kept;
    for (const QString& part : parts) {
        const QString lower = QString(part).replace(QLatin1Char('\\'), QLatin1Char('/')).toLower();
        if (lower.contains(QStringLiteral("/qt/")) && lower.endsWith(QStringLiteral("/bin"))) continue;
        kept.append(part);
    }
    kept.prepend(QFileInfo(m_mtg).absolutePath());
    env.insert(QStringLiteral("PATH"), kept.join(QLatin1Char(';')));
#endif
    return env;
}

QString Compiler::runSync(const QStringList& args, int timeoutMs) const {
    if (m_mtg.isEmpty()) return QString();
    QProcess process;
    process.setProcessEnvironment(processEnv());
    process.setProgram(m_mtg);
    process.setArguments(args);
    process.start();
    process.closeWriteChannel();
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(1000);
    }
    return utf8(process.readAllStandardOutput()) + utf8(process.readAllStandardError());
}

QVector<CodeEntry> Compiler::parseCodes(const QString& text) const {
    QVector<CodeEntry> out;
    const QRegularExpression re(QStringLiteral("^\\s*(E\\d{4})\\s+(.+?)\\s*$"));
    for (const QString& line : text.split('\n')) {
        const QRegularExpressionMatch m = re.match(line);
        if (!m.hasMatch()) continue;
        const QStringList parts = m.captured(2).split(QRegularExpression(QStringLiteral("\\s{2,}")),
                                                     Qt::SkipEmptyParts);
        CodeEntry e;
        e.code = m.captured(1);
        e.zh = parts.value(0);
        e.en = parts.value(1);
        out.append(e);
    }
    return out;
}

QVector<ExampleEntry> Compiler::loadExamples() const {
    QVector<ExampleEntry> out;
    QSet<QString> known;
    QFile file(m_examplesDir + "/manifest.json");
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        file.close();
        for (const QJsonValue& value : doc.array()) {
            const QJsonObject obj = value.toObject();
            ExampleEntry e;
            e.file = obj.value(QStringLiteral("file")).toString();
            if (e.file.isEmpty()) continue;
            e.dialect = wei::dialectFromKey(obj.value(QStringLiteral("std"))
                                            .toString(QStringLiteral("wei27")).toStdString());
            e.hasExpected = obj.contains(QStringLiteral("expected"));
            e.expected = obj.value(QStringLiteral("expected")).toString();
            e.exitCode = obj.value(QStringLiteral("exit")).toInt(0);
            e.stdinText = obj.value(QStringLiteral("stdin")).toString();
            known.insert(e.file);
            out.append(e);
        }
    }
    QDirIterator it(m_examplesDir, QStringList{ QStringLiteral("*.wei") }, QDir::Files);
    while (it.hasNext()) {
        const QString name = QFileInfo(it.next()).fileName();
        if (known.contains(name)) continue;
        ExampleEntry e;
        e.file = name;
        out.append(e);
    }
    return out;
}

QString Compiler::explain(const QString& code) const {
    if (!QRegularExpression(QStringLiteral("^E\\d{4}$")).match(code).hasMatch())
        return QStringLiteral("Invalid error code.");
    return runSync({ QStringLiteral("explain"), code });
}

QStringList Compiler::workspaceFiles() const {
    return QDir(m_workspace).entryList(QStringList{ QStringLiteral("*.wei") },
                                       QDir::Files, QDir::Name);
}

bool Compiler::validName(const QString& name) {
    if (name.isEmpty() || name.contains('/') || name.contains('\\')
        || name.contains(QStringLiteral("..")) || name.contains('\0')) return false;
    if (!name.endsWith(QStringLiteral(".wei"), Qt::CaseInsensitive)) return false;
    for (int i = 0; i < name.size(); ++i) {
        const QChar c = name.at(i);
        const ushort u = c.unicode();
        const bool ok = c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('.')
            || c == QLatin1Char('-') || c == QLatin1Char(' ')
            || (u >= 0x4E00 && u <= 0x9FFF);
        if (!ok) return false;
    }
    return true;
}

bool Compiler::saveFile(const QString& name, const QString& content, QString* error) {
    if (!validName(name)) {
        if (error) *error = QStringLiteral("Invalid file name (flat .wei name only).");
        return false;
    }
    QFile file(m_workspace + "/" + name);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    file.write(content.toUtf8());
    file.close();
    return true;
}

QString Compiler::readFile(const QString& scope, const QString& name) const {
    if (name.contains(QStringLiteral("..")) || name.contains('\0')) return QString();
    QString base = m_repoRoot;
    if (scope == QStringLiteral("workspace")) base = m_workspace;
    else if (scope == QStringLiteral("example")) base = m_examplesDir;
    const QString path = base + "/" + name;
    const QString canonical = QFileInfo(path).canonicalFilePath();
    const QString baseCanonical = QDir(base).canonicalPath();
    if (!canonical.isEmpty() && !baseCanonical.isEmpty() && !canonical.startsWith(baseCanonical + "/")
        && canonical != baseCanonical)
        return QString();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QString();
    return utf8(file.readAll());
}

QVector<wei::Diagnostic> Compiler::toQVector(const std::vector<wei::Diagnostic>& src) {
    QVector<wei::Diagnostic> out;
    for (const auto& d : src) out.append(d);
    return out;
}

void Compiler::build(const BuildRequest& request) {
    if (!available()) {
        m_result = BuildResult();
        m_result.stderrText = QStringLiteral("MTG compiler not found.");
        finish();
        return;
    }
    m_request = request;
    m_result = BuildResult();
    m_emitted = false;

    QString name = request.filename;
    if (!name.endsWith(QStringLiteral(".wei"), Qt::CaseInsensitive)) name += QStringLiteral(".wei");
    if (!validName(name)) name = QStringLiteral("main.wei");

    m_result.srcPath = m_workspace + "/" + name;
#ifdef Q_OS_WIN
    const QString exeSuffix = QStringLiteral(".exe");
#else
    const QString exeSuffix;
#endif
    m_result.exePath = m_workspace + "/" + name.left(name.size() - 4) + exeSuffix;

    if (request.mode == 2) { startRun(); return; }

    {
        QFile source(m_result.srcPath);
        if (source.open(QIODevice::WriteOnly)) {
            source.write(request.code.toUtf8());
            source.close();
        }
    }
    const QString normPath = m_workspace + "/.norm/" + name + ".wei27.txt";
    QDir().mkpath(m_workspace + "/.norm");

    QStringList args;
    args << QStringLiteral("build") << QDir::toNativeSeparators(m_result.srcPath)
         << QStringLiteral("-o") << QDir::toNativeSeparators(m_result.exePath)
         << QStringLiteral("-no-color")
         << (QStringLiteral("-emit-norm:") + QDir::toNativeSeparators(normPath));
    const char* stdArg = wei::dialectArg(request.dialect);
    if (*stdArg) args << (QStringLiteral("-std:") + QString::fromUtf8(stdArg));
    if (request.target == QStringLiteral("win64") || request.target == QStringLiteral("linux64"))
        args << QStringLiteral("-target") << request.target;
    for (const QString& flag : request.flags) args << flag;
    // Keep the displayed command readable: strip the absolute workspace prefix.
    QString display = args.join(QLatin1Char(' '));
    const QString nativeWorkspace = QDir::toNativeSeparators(m_workspace);
    display.replace(nativeWorkspace + QStringLiteral("\\"), QString());
    display.replace(nativeWorkspace + QStringLiteral("/"), QString());
    display.replace(m_workspace + QStringLiteral("/"), QString());
    m_result.command = QStringLiteral("mtg ") + display;

    QProcess* process = new QProcess(this);
    m_process = process;
    process->setProcessEnvironment(processEnv());
    process->setWorkingDirectory(m_workspace);
    process->setProgram(m_mtg);
    process->setArguments(args);
    connect(process, &QProcess::finished, this,
            [this, process](int code, QProcess::ExitStatus status) {
                onBuildDone(process, code, status);
            });
    m_startMs = nowMs();
    process->start();
    process->closeWriteChannel();
    m_timeout->start(60000);
}

void Compiler::onBuildDone(QProcess* process, int exitCode, QProcess::ExitStatus status) {
    m_timeout->stop();
    m_result.buildMs = nowMs() - m_startMs;
    m_result.stdoutText = utf8(process->readAllStandardOutput());
    m_result.stderrText = utf8(process->readAllStandardError());
    m_result.exitCode = exitCode;
    m_result.ok = (exitCode == 0 && status == QProcess::NormalExit);
    m_result.diagnostics = toQVector(wei::parseDiagnostics(
        stdUtf8(m_result.stderrText + QLatin1Char('\n') + m_result.stdoutText)));
    if (!m_result.ok && m_result.diagnostics.isEmpty()) {
        wei::Diagnostic d;
        d.severity = "error";
        d.message = QStringLiteral("Build failed").toStdString();
        d.raw = stdUtf8(m_result.stderrText.isEmpty() ? m_result.stdoutText : m_result.stderrText);
        m_result.diagnostics.append(d);
    }
    {
        QFile norm(m_workspace + "/.norm/" + QFileInfo(m_result.srcPath).fileName() + ".wei27.txt");
        if (norm.open(QIODevice::ReadOnly)) {
            m_result.normalized = utf8(norm.readAll());
            norm.close();
        }
    }
    process->deleteLater();
    m_process = nullptr;

    if (m_result.ok && (m_request.mode == 1 || m_request.mode == 3)) startRun();
    else finish();
}

void Compiler::startRun() {
    m_result.hasRun = true;
    if (m_request.target == QStringLiteral("linux64")) {
        m_result.runStderr = QStringLiteral("linux64 produces an ELF binary; it cannot run on Windows.");
        finish();
        return;
    }
    if (!QFileInfo::exists(m_result.exePath)) {
        m_result.runStderr = QStringLiteral("No executable yet - build the program first.");
        finish();
        return;
    }
    QProcess* process = new QProcess(this);
    m_process = process;
    process->setProcessEnvironment(processEnv());
    process->setWorkingDirectory(m_workspace);
    process->setProgram(m_result.exePath);
    connect(process, &QProcess::finished, this,
            [this, process](int code, QProcess::ExitStatus status) {
                onRunDone(process, code, status);
            });
    m_startMs = nowMs();
    process->start();
    if (!m_request.stdinText.isEmpty()) process->write(m_request.stdinText.toUtf8());
    process->closeWriteChannel();
    m_timeout->start(12000);
}

void Compiler::onRunDone(QProcess* process, int exitCode, QProcess::ExitStatus) {
    m_timeout->stop();
    m_result.runMs = nowMs() - m_startMs;
    m_result.runStdout = utf8(process->readAllStandardOutput());
    m_result.runStderr = utf8(process->readAllStandardError());
    m_result.runExitCode = exitCode;
    m_result.runOk = (exitCode == 0 && !m_result.runTimedOut);
    if (m_request.hasExpected) {
        m_result.matchChecked = true;
        m_result.expected = fromCore(wei::normalizeOutput(stdUtf8(m_request.expected)));
        m_result.match = (fromCore(wei::normalizeOutput(stdUtf8(m_result.runStdout))) == m_result.expected
                          && m_result.runExitCode == m_request.expectedExit);
    }
    process->deleteLater();
    m_process = nullptr;
    finish();
}

void Compiler::finish() {
    if (m_emitted) return;
    m_emitted = true;
    emit buildFinished();
}
