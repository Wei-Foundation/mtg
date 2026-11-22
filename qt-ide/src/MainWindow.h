#pragma once

#include <QByteArray>
#include <QColor>
#include <QMainWindow>
#include <QMap>
#include <QSet>
#include <QStringList>
#include <QVector>

#include "CodeEditor.h"
#include "Compiler.h"
#include "Debugger.h"
#include "StatusBar.h"
#include "TitleBar.h"
#include "wei_core.h"

class QAction;
class QCloseEvent;
class QComboBox;
class QEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QMenu;
class QMenuBar;
class QMouseEvent;
class QPushButton;
class QShowEvent;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QTextEdit;
class QTimer;
class QToolButton;
class QTreeWidget;
class QWidget;

struct TabData {
    QString name;
    QString scope;
    wei::Dialect dialect = wei::Dialect::Wei27;
    bool dirty = false;
    bool hasExpected = false;
    QString expected;
    QString stdinText;
    int expectedExit = 0;
};

// A VS Code style IDE for the Wei language.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString& repoRoot, QWidget* parent = nullptr);
    void runDemo() { buildRun(); }
    void setStatus(const QString& text, bool bad = false);
    void configureDemo(int darkMode, int bottomTab, int sideTab);

protected:
    void closeEvent(QCloseEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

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
    void toggleMaximized();

    // Debugging
    void debugStart();
    void debugStepOver();
    void debugStepInto();
    void debugStepOut();
    void debugStop();
    void onDebugLine(int line);
    void onDebugState(bool active);
    void onDebugOutput(const QString& text);
    void onDebugUpdated();
    void onBreakpointsChanged();
    void showActivity(int index);

private:
    void createUi();
    void createActions();
    void applyTheme();
    void updateWindowShape();
    void loadSettings();
    void saveSettings();
    void refreshFiles();
    void refreshExamples();
    void refreshOutline();
    void refreshProblems(const BuildResult& result);
    void showResult(const BuildResult& result);
    void openDocument(const QString& name, const QString& scope, const QString& content,
                      wei::Dialect dialect, const ExampleEntry* example);
    void doBuild(int mode);
    BuildRequest makeRequest(int mode);
    CodeEditor* editor() const;
    TabData* tabData();
    void refreshIcons();
    QColor foreground() const;
    QColor muted() const;
    QColor accent() const;
    QPushButton* addActivityButton(const QString& glyph, const QString& tooltip);
    static wei::Dialect guessDialect(const QString& name, const QString& code);

    Compiler* m_compiler = nullptr;
    Debugger* m_debugger = nullptr;
    QString m_repoRoot;

    QWidget* m_central = nullptr;
    QWidget* m_root = nullptr;
    TitleBar* m_titleBar = nullptr;
    QMenuBar* m_menuBar = nullptr;
    StatusBar* m_statusBar = nullptr;

    // Activity bar + side bar
    QWidget* m_activityBar = nullptr;
    QPushButton* m_actExplorer = nullptr;
    QPushButton* m_actDebug = nullptr;
    QStackedWidget* m_sideStack = nullptr;

    // Explorer views
    QListWidget* m_fileList = nullptr;
    QListWidget* m_exampleList = nullptr;
    QListWidget* m_outlineList = nullptr;
    QLineEdit* m_exampleSearch = nullptr;

    // Debug views
    QTreeWidget* m_debugVars = nullptr;
    QListWidget* m_debugStack = nullptr;
    QListWidget* m_debugBreakpoints = nullptr;
    QTextEdit* m_debugConsole = nullptr;
    QPushButton* m_dbgContinue = nullptr;
    QPushButton* m_dbgStepOver = nullptr;
    QPushButton* m_dbgStepInto = nullptr;
    QPushButton* m_dbgStepOut = nullptr;
    QPushButton* m_dbgStop = nullptr;

    // Editor
    QLabel* m_breadcrumb = nullptr;
    QTabWidget* m_editorTabs = nullptr;
    QComboBox* m_dialectBox = nullptr;

    // Panel
    QTabWidget* m_panelTabs = nullptr;
    QListWidget* m_problemList = nullptr;
    QListWidget* m_codeList = nullptr;
    QTextEdit* m_outputView = nullptr;
    QTextEdit* m_buildLog = nullptr;
    QTextEdit* m_normView = nullptr;
    QTextEdit* m_explainView = nullptr;
    QTextEdit* m_pipelineView = nullptr;
    QTextEdit* m_helpView = nullptr;
    QLabel* m_runMeta = nullptr;
    QLabel* m_commandLabel = nullptr;
    QLabel* m_exampleInfo = nullptr;
    QLineEdit* m_stdinEdit = nullptr;

    QMenu* m_menu = nullptr;
    QMap<QWidget*, TabData> m_tabs;
    QVector<wei::Diagnostic> m_lastDiagnostics;
    QString m_lastBuiltFile;

    Qt::Edges m_edge = Qt::Edges();
    bool m_dark = true;
    bool m_busy = false;
    QString m_target = QStringLiteral("win64");
    QString m_checkFlag;
    QStringList m_flags;
    QByteArray m_savedGeometry;
    int m_fontSize = 10;
    QTimer* m_dprTimer = nullptr;
    qreal m_lastDpr = 1.0;
};
