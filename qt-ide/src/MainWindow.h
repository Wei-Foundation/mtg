#pragma once

#include <QMainWindow>
#include <QMap>
#include <QStringList>
#include <QVector>

#include "CodeEditor.h"
#include "Compiler.h"
#include "wei_core.h"

class QCloseEvent;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QTabWidget;
class QTextEdit;
class QAction;

struct TabData {
    QString name;
    QString scope;                 // workspace / example
    wei::Dialect dialect = wei::Dialect::Wei27;
    bool dirty = false;
    bool hasExpected = false;
    QString expected;
    QString stdinText;
    int expectedExit = 0;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString& repoRoot, QWidget* parent = nullptr);

    // Automated GUI check: trigger "build and run" shortly after startup.
    void runDemo() { buildRun(); }

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void newFile();
    void openFile();
    void saveFile();
    void buildRun();
    void buildOnly();
    void runOnly();
    void verify();
    void onBuildFinished();
    void onDialectChanged(int index);
    void onTabChanged(int index);
    void onTabClose(int index);
    void onExampleActivated(QListWidgetItem* item);
    void onFileActivated(QListWidgetItem* item);
    void onOutlineActivated(QListWidgetItem* item);
    void onProblemActivated(QListWidgetItem* item);
    void onCodeActivated(QListWidgetItem* item);
    void onExampleSearch(const QString& text);
    void onOptions();
    void toggleTheme();
    void onCursorChanged(int line, int col);
    void showHelp();
    void about();

private:
    void createUi();
    void createActions();
    void applyTheme();
    void loadSettings();
    void saveSettings();
    void refreshFiles();
    void refreshExamples();
    void refreshOutline();
    void refreshProblems(const BuildResult& result);
    void showResult(const BuildResult& result);
    void openDocument(const QString& name, const QString& scope, const QString& content,
                      wei::Dialect dialect, const ExampleEntry* example);
    void setStatus(const QString& text, bool bad = false);
    void doBuild(int mode);
    BuildRequest makeRequest(int mode);
    CodeEditor* editor() const;
    TabData* tabData();
    static wei::Dialect guessDialect(const QString& name, const QString& code);

    Compiler* m_compiler = nullptr;
    QString m_repoRoot;

    QTabWidget* m_editorTabs = nullptr;
    QTabWidget* m_sideTabs = nullptr;
    QTabWidget* m_bottomTabs = nullptr;

    QListWidget* m_fileList = nullptr;
    QListWidget* m_exampleList = nullptr;
    QListWidget* m_outlineList = nullptr;
    QListWidget* m_problemList = nullptr;
    QListWidget* m_codeList = nullptr;

    QLineEdit* m_exampleSearch = nullptr;
    QLineEdit* m_stdinEdit = nullptr;

    QTextEdit* m_outputView = nullptr;
    QTextEdit* m_buildLog = nullptr;
    QTextEdit* m_normView = nullptr;
    QTextEdit* m_explainView = nullptr;
    QTextEdit* m_pipelineView = nullptr;
    QTextEdit* m_helpView = nullptr;

    QLabel* m_runMeta = nullptr;
    QLabel* m_commandLabel = nullptr;
    QLabel* m_exampleInfo = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_posLabel = nullptr;

    QComboBox* m_dialectBox = nullptr;
    QAction* m_themeAction = nullptr;

    QMap<QWidget*, TabData> m_tabs;
    QVector<wei::Diagnostic> m_lastDiagnostics;
    QString m_lastBuiltFile;

    bool m_dark = false;
    bool m_busy = false;
    QString m_target = QStringLiteral("win64");
    QString m_checkFlag;
    QStringList m_flags;
    int m_fontSize = 12;
};
