#pragma once

#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVector>

#include "wei_core.h"

class QTimer;

struct ExampleEntry {
    QString file;
    wei::Dialect dialect = wei::Dialect::Wei27;
    QString expected;
    QString stdinText;
    int exitCode = 0;
    bool hasExpected = false;
};

struct CodeEntry {
    QString code;
    QString zh;
    QString en;
};

struct BuildRequest {
    QString filename;
    QString code;
    wei::Dialect dialect = wei::Dialect::Wei27;
    QString target = QStringLiteral("win64");
    QStringList flags;
    int mode = 1;               // 0 build only, 1 build+run, 2 run only, 3 verify
    QString stdinText;
    QString expected;
    int expectedExit = 0;
    bool hasExpected = false;
};

struct BuildResult {
    bool ok = false;
    int exitCode = 0;
    QString stdoutText;
    QString stderrText;
    QString command;
    QString normalized;
    QString srcPath;
    QString exePath;
    qint64 buildMs = 0;
    QVector<wei::Diagnostic> diagnostics;

    bool hasRun = false;
    bool runOk = false;
    bool runTimedOut = false;
    QString runStdout;
    QString runStderr;
    int runExitCode = 0;
    qint64 runMs = 0;
    bool matchChecked = false;
    bool match = false;
    QString expected;
};

class Compiler : public QObject {
    Q_OBJECT
public:
    explicit Compiler(QObject* parent = nullptr);

    bool configure(const QString& repoRoot);
    bool available() const { return !m_mtg.isEmpty(); }
    QString mtgPath() const { return m_mtg; }
    QString repoRoot() const { return m_repoRoot; }
    QString workspace() const { return m_workspace; }
    QString examplesDir() const { return m_examplesDir; }

    QString version() const { return m_version; }
    QString pipeline() const { return m_pipeline; }
    QVector<CodeEntry> codes() const { return m_codes; }
    QVector<ExampleEntry> examples() const { return m_examples; }

    QString explain(const QString& code) const;
    QStringList workspaceFiles() const;
    bool saveFile(const QString& name, const QString& content, QString* error = nullptr);
    QString readFile(const QString& scope, const QString& name) const;

    void build(const BuildRequest& request);
    BuildResult lastResult() const { return m_result; }

signals:
    void buildFinished();       // read the result with lastResult()

private:
    QProcessEnvironment processEnv() const;
    QString runSync(const QStringList& args, int timeoutMs = 10000) const;
    void startRun();
    void finish();
    void onBuildDone(QProcess* process, int exitCode, QProcess::ExitStatus status);
    void onRunDone(QProcess* process, int exitCode, QProcess::ExitStatus status);
    QVector<CodeEntry> parseCodes(const QString& text) const;
    QVector<ExampleEntry> loadExamples() const;
    static bool validName(const QString& name);
    static QVector<wei::Diagnostic> toQVector(const std::vector<wei::Diagnostic>& src);

    QString m_mtg;
    QString m_repoRoot;
    QString m_workspace;
    QString m_examplesDir;
    QString m_version;
    QString m_pipeline;
    QVector<CodeEntry> m_codes;
    QVector<ExampleEntry> m_examples;

    BuildRequest m_request;
    BuildResult m_result;
    QProcess* m_process = nullptr;
    QTimer* m_timeout = nullptr;
    qint64 m_startMs = 0;
    bool m_emitted = false;
};
