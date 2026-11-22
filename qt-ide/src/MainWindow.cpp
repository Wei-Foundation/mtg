#include "MainWindow.h"

#include "HiDPI.h"
#include "SvgIcons.h"
#include "WindowEffects.h"
#include "ReleaseInfo.h"

#include <algorithm>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPalette>
#include <QPushButton>
#include <QSettings>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QWindow>

namespace {

// Panel tab order (kept in sync with the tabs created in createUi()).
enum PanelTab {
    ProblemsTab = 0,
    OutputTab,
    BuildTab,
    DebugConsoleTab,
    NormTab,
    CodesTab,
    PipelineTab,
    HelpTab
};

// Activity bar page order.
enum ActivityPage { ExplorerPage = 0, DebugPage = 1 };

QString fromCore(const std::string& s) {
    return QString::fromUtf8(s.data(), static_cast<int>(s.size()));
}

std::string toCore(const QString& s) {
    const QByteArray b = s.toUtf8();
    return std::string(b.constData(), static_cast<size_t>(b.size()));
}

QTextEdit* makeLog(QWidget* parent) {
    auto* view = new QTextEdit(parent);
    view->setReadOnly(true);
    view->setLineWrapMode(QTextEdit::NoWrap);
    QFont f("Consolas", 10);
    f.setStyleHint(QFont::Monospace);
    view->setFont(f);
    return view;
}

void styleSection(QLabel* label) {
    label->setObjectName(QStringLiteral("SectionHead"));
}

const char* kHelpHtml = R"HTML(
<h3>BlockFlow · 维语言 IDE</h3>
<p>基于 Qt 6 Widgets 与仓库自带的 MTG 编译器，全程本机运行，无网络请求。界面参考 VS Code：标题栏、顶部菜单栏、活动栏、侧边栏、编辑区、底部面板与状态条。</p>
<h4>快捷键</h4>
<table>
<tr><td><b>F5</b></td><td>编译并运行</td></tr>
<tr><td><b>Ctrl+B</b></td><td>仅编译</td></tr>
<tr><td><b>Ctrl+F5</b></td><td>运行已生成程序</td></tr>
<tr><td><b>Ctrl+S</b></td><td>保存到 ide/workspace/</td></tr>
<tr><td><b>Ctrl+Space</b></td><td>代码补全</td></tr>
<tr><td><b>Ctrl+/</b></td><td>注释 / 取消注释</td></tr>
<tr><td><b>Tab / Shift+Tab</b></td><td>缩进 / 反缩进</td></tr>
<tr><td><b>Ctrl+F2 / 点击行号槽</b></td><td>切换断点</td></tr>
<tr><td><b>F6</b></td><td>启动 / 继续调试</td></tr>
<tr><td><b>F10 / F11 / Shift+F11</b></td><td>单步跳过 / 步入 / 步出</td></tr>
<tr><td><b>Shift+F5</b></td><td>停止调试</td></tr>
</table>
<h4>关于调试</h4>
<p>mtg 是原生 AOT 编译器，不暴露解释器或调试协议。因此这里提供的是<b>源码级模拟调试</b>：逐行执行源码、维护变量表、计算整数表达式、命中断点时暂停。它不是机器级调试器，UI 中也如实标注。</p>
<h4>工作流程</h4>
<ol>
<li>侧边栏「示例」打开官方示例，或「新建」写一份 .wei。</li>
<li>顶部菜单栏 / 顶部栏切换方言：Wei 27 / 中文 / 文言。</li>
<li>按 F5：调用 mtg build 生成原生程序，再运行并捕获 stdout/stderr。</li>
<li>报错时切到「问题」面板，双击条目跳到出错行列；「错误码手册」查 mtg explain。</li>
<li>「规范化源码」展示 -emit-norm 的方言改写结果（仅中文/文言会生成）。</li>
<li>「校验示例」按 manifest.json 比对预期输出与退出码。</li>
</ol>
)HTML";

} // namespace

MainWindow::MainWindow(const QString& repoRoot, QWidget* parent)
    : QMainWindow(parent), m_repoRoot(repoRoot) {
    // The .ico is used by Windows for the taskbar / window icon. It is never
    // rendered as a decorative logo inside the UI.
    setWindowIcon(QIcon(QStringLiteral(":/icons/appicon.ico")));

    m_compiler = new Compiler(this);
    // Silent configuration: a missing compiler is reported in the status bar,
    // never through a modal dialog on startup.
    m_compiler->configure(repoRoot);

    m_debugger = new Debugger(this);

    loadSettings();
    createUi();
    if (!m_savedGeometry.isEmpty()) restoreGeometry(m_savedGeometry);
    createActions();
    applyTheme();

    QString start;
    if (m_compiler->workspaceFiles().contains(QStringLiteral("hello.wei")))
        start = m_compiler->readFile(QStringLiteral("workspace"), QStringLiteral("hello.wei"));
    if (start.isEmpty()) start = fromCore(wei::snippets().front().text);
    openDocument(QStringLiteral("hello.wei"), QStringLiteral("workspace"), start,
                 wei::Dialect::Wei27, nullptr);

    m_statusBar->setCompiler(m_compiler->version().section(QStringLiteral(" - "), 0, 0));
    m_statusBar->setTarget(m_target);
    setStatus(m_compiler->available() ? QStringLiteral("就绪") : QStringLiteral("编译器不可用"),
              !m_compiler->available());

    qApp->installEventFilter(this);
    updateWindowShape();

    // Re-rasterise SVG icons when the window is moved to a monitor with a
    // different scale factor. No animations are involved.
    m_lastDpr = hidpi::dpr();
    m_dprTimer = new QTimer(this);
    m_dprTimer->setInterval(600);
    connect(m_dprTimer, &QTimer::timeout, this, [this]() {
        const qreal current = hidpi::dpr();
        if (qAbs(current - m_lastDpr) > 0.01) {
            m_lastDpr = current;
            refreshIcons();
        }
    });
    m_dprTimer->start();
}

QColor MainWindow::foreground() const {
    return QColor(m_dark ? QStringLiteral("#d4d4d4") : QStringLiteral("#333333"));
}
QColor MainWindow::muted() const {
    return QColor(m_dark ? QStringLiteral("#858585") : QStringLiteral("#6c6c6c"));
}
QColor MainWindow::accent() const { return QColor(QStringLiteral("#007acc")); }

/* ---------------- UI construction ---------------- */

QPushButton* MainWindow::addActivityButton(const QString& glyph, const QString& tooltip) {
    auto* button = new QPushButton(glyph, m_activityBar);
    button->setObjectName(QStringLiteral("ActivityButton"));
    button->setCheckable(true);
    button->setFixedSize(48, 44);
    button->setToolTip(tooltip);
    button->setCursor(Qt::PointingHandCursor);
    qobject_cast<QVBoxLayout*>(m_activityBar->layout())->addWidget(button);
    return button;
}

void MainWindow::createUi() {
    setWindowTitle(QStringLiteral("BlockFlow 1.0.0 正式版 · Wei/MTG IDE"));
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    setAttribute(Qt::WA_TranslucentBackground, true);
    resize(1320, 860);
    setMinimumSize(900, 620);

    m_central = new QWidget(this);
    m_central->setObjectName(QStringLiteral("Central"));
    setCentralWidget(m_central);
    auto* outer = new QVBoxLayout(m_central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    m_root = new QWidget(m_central);
    m_root->setObjectName(QStringLiteral("RootCard"));
    outer->addWidget(m_root);
    auto* rootLayout = new QVBoxLayout(m_root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // ---- title bar ----
    m_titleBar = new TitleBar(m_root);
    rootLayout->addWidget(m_titleBar);

    // ---- top bar: VS Code style menu row + compact icon-only tools ----
    auto* topBar = new QWidget(m_root);
    topBar->setObjectName(QStringLiteral("TopBar"));
    topBar->setFixedHeight(30);
    auto* topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(6, 0, 8, 0);
    topLayout->setSpacing(2);
    m_menuBar = new QMenuBar(topBar);
    m_menuBar->setObjectName(QStringLiteral("MainMenu"));
    topLayout->addWidget(m_menuBar);
    topLayout->addStretch(1);
    rootLayout->addWidget(topBar);

    // ---- main horizontal split: activity bar | side bar | editor ----
    auto* mainSplit = new QSplitter(Qt::Horizontal, m_root);
    mainSplit->setObjectName(QStringLiteral("MainSplit"));
    rootLayout->addWidget(mainSplit, 1);

    // Activity bar (icon only, no text beside the SVG).
    m_activityBar = new QWidget(mainSplit);
    m_activityBar->setObjectName(QStringLiteral("ActivityBar"));
    m_activityBar->setFixedWidth(48);
    auto* actLayout = new QVBoxLayout(m_activityBar);
    actLayout->setContentsMargins(0, 4, 0, 0);
    actLayout->setSpacing(2);
    m_actExplorer = addActivityButton(QString(), QStringLiteral("资源管理器"));
    m_actDebug = addActivityButton(QString(), QStringLiteral("运行和调试"));
    m_actExplorer->setChecked(true);
    actLayout->addStretch(1);
    mainSplit->addWidget(m_activityBar);

    // Side bar (stacked explorer / debug pages).
    m_sideStack = new QStackedWidget(mainSplit);
    m_sideStack->setObjectName(QStringLiteral("SideBar"));
    m_sideStack->setMinimumWidth(200);

    // -- Explorer page --
    auto* explorer = new QWidget;
    auto* ex = new QVBoxLayout(explorer);
    ex->setContentsMargins(0, 0, 0, 0);
    ex->setSpacing(0);

    m_exampleSearch = new QLineEdit(explorer);
    m_exampleSearch->setObjectName(QStringLiteral("SideSearch"));
    m_exampleSearch->setPlaceholderText(QStringLiteral("搜索示例…"));
    ex->addWidget(m_exampleSearch);

    auto* exHead = new QLabel(QStringLiteral("示例 · 双击打开"), explorer);
    styleSection(exHead);
    ex->addWidget(exHead);
    m_exampleList = new QListWidget(explorer);
    m_exampleList->setObjectName(QStringLiteral("SideList"));
    ex->addWidget(m_exampleList, 3);

    auto* fileHead = new QLabel(QStringLiteral("工作区 .wei"), explorer);
    styleSection(fileHead);
    ex->addWidget(fileHead);
    m_fileList = new QListWidget(explorer);
    m_fileList->setObjectName(QStringLiteral("SideList"));
    ex->addWidget(m_fileList, 2);

    auto* outlineHead = new QLabel(QStringLiteral("大纲"), explorer);
    styleSection(outlineHead);
    ex->addWidget(outlineHead);
    m_outlineList = new QListWidget(explorer);
    m_outlineList->setObjectName(QStringLiteral("SideList"));
    ex->addWidget(m_outlineList, 2);

    m_exampleInfo = new QLabel(QStringLiteral("从示例库选择一个程序"), explorer);
    m_exampleInfo->setObjectName(QStringLiteral("Hint"));
    m_exampleInfo->setWordWrap(true);
    m_exampleInfo->setMaximumHeight(90);
    ex->addWidget(m_exampleInfo);
    m_sideStack->addWidget(explorer);

    // -- Debug page --
    auto* debugPage = new QWidget;
    auto* dbg = new QVBoxLayout(debugPage);
    dbg->setContentsMargins(0, 0, 0, 0);
    dbg->setSpacing(0);

    auto* dbgBar = new QWidget(debugPage);
    dbgBar->setObjectName(QStringLiteral("DebugToolbar"));
    auto* dbgBarLayout = new QHBoxLayout(dbgBar);
    dbgBarLayout->setContentsMargins(4, 4, 4, 4);
    dbgBarLayout->setSpacing(2);
    auto makeDbgButton = [dbgBar](const QString& glyph, const QString& tip) {
        auto* b = new QPushButton(glyph, dbgBar);
        b->setObjectName(QStringLiteral("DebugButton"));
        b->setFixedSize(28, 26);
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };
    m_dbgContinue = makeDbgButton(QStringLiteral("▶"), QStringLiteral("启动 / 继续 (F6)"));
    m_dbgStepOver = makeDbgButton(QStringLiteral("⤼"), QStringLiteral("单步跳过 (F10)"));
    m_dbgStepInto = makeDbgButton(QStringLiteral("↓"), QStringLiteral("单步进入 (F11)"));
    m_dbgStepOut = makeDbgButton(QStringLiteral("↑"), QStringLiteral("单步跳出 (Shift+F11)"));
    m_dbgStop = makeDbgButton(QStringLiteral("■"), QStringLiteral("停止 (Shift+F5)"));
    dbgBarLayout->addWidget(m_dbgContinue);
    dbgBarLayout->addWidget(m_dbgStepOver);
    dbgBarLayout->addWidget(m_dbgStepInto);
    dbgBarLayout->addWidget(m_dbgStepOut);
    dbgBarLayout->addWidget(m_dbgStop);
    dbgBarLayout->addStretch(1);
    dbg->addWidget(dbgBar);

    auto* varsHead = new QLabel(QStringLiteral("变量"), debugPage);
    styleSection(varsHead);
    dbg->addWidget(varsHead);
    m_debugVars = new QTreeWidget(debugPage);
    m_debugVars->setObjectName(QStringLiteral("SideList"));
    m_debugVars->setHeaderLabels({ QStringLiteral("名称"), QStringLiteral("值") });
    m_debugVars->setRootIsDecorated(false);
    m_debugVars->setAlternatingRowColors(false);
    dbg->addWidget(m_debugVars, 3);

    auto* stackHead = new QLabel(QStringLiteral("调用堆栈"), debugPage);
    styleSection(stackHead);
    dbg->addWidget(stackHead);
    m_debugStack = new QListWidget(debugPage);
    m_debugStack->setObjectName(QStringLiteral("SideList"));
    dbg->addWidget(m_debugStack, 2);

    auto* bpHead = new QLabel(QStringLiteral("断点"), debugPage);
    styleSection(bpHead);
    dbg->addWidget(bpHead);
    m_debugBreakpoints = new QListWidget(debugPage);
    m_debugBreakpoints->setObjectName(QStringLiteral("SideList"));
    dbg->addWidget(m_debugBreakpoints, 2);
    m_sideStack->addWidget(debugPage);
    mainSplit->addWidget(m_sideStack);

    // -- Editor area --
    auto* editorHost = new QWidget(mainSplit);
    editorHost->setObjectName(QStringLiteral("EditorHost"));
    auto* editorHostLayout = new QVBoxLayout(editorHost);
    editorHostLayout->setContentsMargins(0, 0, 0, 0);
    editorHostLayout->setSpacing(0);

    auto* editorVertical = new QSplitter(Qt::Vertical, editorHost);
    editorVertical->setObjectName(QStringLiteral("EditorVertical"));
    editorHostLayout->addWidget(editorVertical, 1);

    auto* editorTop = new QWidget(editorVertical);
    auto* editorTopLayout = new QVBoxLayout(editorTop);
    editorTopLayout->setContentsMargins(0, 0, 0, 0);
    editorTopLayout->setSpacing(0);

    m_breadcrumb = new QLabel(QStringLiteral("hello.wei"), editorTop);
    m_breadcrumb->setObjectName(QStringLiteral("Breadcrumb"));
    m_breadcrumb->setFixedHeight(22);
    editorTopLayout->addWidget(m_breadcrumb);

    m_editorTabs = new QTabWidget(editorTop);
    m_editorTabs->setObjectName(QStringLiteral("EditorTabs"));
    m_editorTabs->setTabsClosable(true);
    m_editorTabs->setMovable(true);
    m_editorTabs->setDocumentMode(true);
    m_editorTabs->setIconSize(QSize(13, 13));
    editorTopLayout->addWidget(m_editorTabs, 1);
    editorVertical->addWidget(editorTop);

    // -- Panel --
    m_panelTabs = new QTabWidget(editorVertical);
    m_panelTabs->setObjectName(QStringLiteral("Panel"));
    m_panelTabs->setDocumentMode(true);
    m_panelTabs->setIconSize(QSize(13, 13));

    // Problems
    m_problemList = new QListWidget;
    m_problemList->setObjectName(QStringLiteral("SideList"));
    m_panelTabs->addTab(m_problemList, QStringLiteral("问题"));

    // Output
    auto* outPage = new QWidget;
    auto* outLayout = new QVBoxLayout(outPage);
    outLayout->setContentsMargins(6, 6, 6, 6);
    outLayout->setSpacing(3);
    m_runMeta = new QLabel(QStringLiteral("尚未运行程序。按 F5 编译并运行。"));
    m_runMeta->setObjectName(QStringLiteral("Hint"));
    outLayout->addWidget(m_runMeta);
    m_outputView = makeLog(outPage);
    outLayout->addWidget(m_outputView, 1);
    auto* stdinRow = new QWidget;
    auto* stdinLayout = new QHBoxLayout(stdinRow);
    stdinLayout->setContentsMargins(0, 0, 0, 0);
    stdinLayout->addWidget(new QLabel(QStringLiteral("stdin")));
    m_stdinEdit = new QLineEdit;
    m_stdinEdit->setPlaceholderText(QStringLiteral("运行程序时传入，留空则不传"));
    stdinLayout->addWidget(m_stdinEdit, 1);
    outLayout->addWidget(stdinRow);
    m_panelTabs->addTab(outPage, QStringLiteral("输出"));

    // Build log
    auto* buildPage = new QWidget;
    auto* buildLayout = new QVBoxLayout(buildPage);
    buildLayout->setContentsMargins(6, 6, 6, 6);
    m_commandLabel = new QLabel(QStringLiteral("尚未编译。"));
    m_commandLabel->setObjectName(QStringLiteral("Hint"));
    buildLayout->addWidget(m_commandLabel);
    m_buildLog = makeLog(buildPage);
    buildLayout->addWidget(m_buildLog, 1);
    m_panelTabs->addTab(buildPage, QStringLiteral("编译日志"));

    // Debug console
    m_debugConsole = makeLog(m_panelTabs);
    m_panelTabs->addTab(m_debugConsole, QStringLiteral("调试控制台"));

    // Normalized source
    auto* normPage = new QWidget;
    auto* normLayout = new QVBoxLayout(normPage);
    normLayout->setContentsMargins(6, 6, 6, 6);
    auto* normNote = new QLabel(QStringLiteral("-emit-norm：方言改写后的 wei27 源码"));
    normNote->setObjectName(QStringLiteral("Hint"));
    normLayout->addWidget(normNote);
    m_normView = makeLog(normPage);
    normLayout->addWidget(m_normView, 1);
    m_panelTabs->addTab(normPage, QStringLiteral("规范化源码"));

    // Error code manual
    auto* codesSplitter = new QSplitter(Qt::Horizontal);
    m_codeList = new QListWidget;
    m_codeList->setObjectName(QStringLiteral("SideList"));
    m_codeList->setMinimumWidth(190);
    m_codeList->setMaximumWidth(330);
    codesSplitter->addWidget(m_codeList);
    m_explainView = makeLog(codesSplitter);
    m_explainView->setLineWrapMode(QTextEdit::WidgetWidth);
    codesSplitter->addWidget(m_explainView);
    codesSplitter->setSizes({ 230, 700 });
    m_panelTabs->addTab(codesSplitter, QStringLiteral("错误码手册"));

    // Pipeline (text only; no decorative artwork)
    m_pipelineView = makeLog(m_panelTabs);
    m_pipelineView->setLineWrapMode(QTextEdit::WidgetWidth);
    m_pipelineView->setPlainText(m_compiler->pipeline());
    m_panelTabs->addTab(m_pipelineView, QStringLiteral("编译流程"));

    // Help
    m_helpView = new QTextEdit(m_panelTabs);
    m_helpView->setReadOnly(true);
    m_helpView->setHtml(QString::fromUtf8(kHelpHtml));
    m_panelTabs->addTab(m_helpView, QStringLiteral("帮助"));

    for (const CodeEntry& c : m_compiler->codes()) {
        auto* item = new QListWidgetItem(c.code + QStringLiteral("  ") + c.zh);
        item->setData(Qt::UserRole, c.code);
        m_codeList->addItem(item);
    }

    editorVertical->addWidget(m_panelTabs);
    editorVertical->setStretchFactor(0, 4);
    editorVertical->setStretchFactor(1, 1);
    editorVertical->setSizes({ 580, 220 });

    mainSplit->addWidget(editorHost);
    mainSplit->setStretchFactor(0, 0);
    mainSplit->setStretchFactor(1, 0);
    mainSplit->setStretchFactor(2, 1);
    mainSplit->setSizes({ 48, 250, 1022 });

    // ---- status bar ----
    m_statusBar = new StatusBar(m_root);
    rootLayout->addWidget(m_statusBar);

    // ---- connections ----
    connect(m_editorTabs, &QTabWidget::currentChanged, this, &MainWindow::onTabChanged);
    connect(m_editorTabs, &QTabWidget::tabCloseRequested, this, &MainWindow::onTabClose);
    connect(m_exampleList, &QListWidget::itemDoubleClicked, this, &MainWindow::onExampleActivated);
    connect(m_fileList, &QListWidget::itemDoubleClicked, this, &MainWindow::onFileActivated);
    connect(m_outlineList, &QListWidget::itemDoubleClicked, this, &MainWindow::onOutlineActivated);
    connect(m_problemList, &QListWidget::itemDoubleClicked, this, &MainWindow::onProblemActivated);
    connect(m_codeList, &QListWidget::itemClicked, this, &MainWindow::onCodeActivated);
    connect(m_exampleSearch, &QLineEdit::textChanged, this, &MainWindow::onExampleSearch);
    connect(m_compiler, &Compiler::buildFinished, this, &MainWindow::onBuildFinished);

    connect(m_titleBar, &TitleBar::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_titleBar, &TitleBar::maximizeRequested, this, &MainWindow::toggleMaximized);
    connect(m_titleBar, &TitleBar::closeRequested, this, &QWidget::close);

    connect(m_actExplorer, &QPushButton::clicked, this, [this]() { showActivity(ExplorerPage); });
    connect(m_actDebug, &QPushButton::clicked, this, [this]() { showActivity(DebugPage); });

    connect(m_dbgContinue, &QPushButton::clicked, this, &MainWindow::debugStart);
    connect(m_dbgStepOver, &QPushButton::clicked, this, &MainWindow::debugStepOver);
    connect(m_dbgStepInto, &QPushButton::clicked, this, &MainWindow::debugStepInto);
    connect(m_dbgStepOut, &QPushButton::clicked, this, &MainWindow::debugStepOut);
    connect(m_dbgStop, &QPushButton::clicked, this, &MainWindow::debugStop);

    connect(m_debugger, &Debugger::lineChanged, this, &MainWindow::onDebugLine);
    connect(m_debugger, &Debugger::stateChanged, this, &MainWindow::onDebugState);
    connect(m_debugger, &Debugger::output, this, &MainWindow::onDebugOutput);
    connect(m_debugger, &Debugger::updated, this, &MainWindow::onDebugUpdated);

    m_dbgStop->setEnabled(false);
}

void MainWindow::createActions() {
    m_menu = m_titleBar->menu();
    m_menu->setTitle(QStringLiteral("主菜单"));

    auto addAction = [this](QMenu* menu, const QString& text,
                            const QKeySequence& shortcut,
                            const char* slot) -> QAction* {
        QAction* a = new QAction(text, this);
        if (!shortcut.isEmpty()) a->setShortcut(shortcut);
        menu->addAction(a);
        if (slot) connect(a, SIGNAL(triggered(bool)), this, slot);
        if (m_menu) m_menu->addAction(a);
        return a;
    };

    // File menu
    QMenu* fileMenu = m_menuBar->addMenu(QStringLiteral("文件"));
    addAction(fileMenu, QStringLiteral("新建"), QKeySequence::New, SLOT(newFile()));
    addAction(fileMenu, QStringLiteral("打开…"), QKeySequence::Open, SLOT(openFile()));
    addAction(fileMenu, QStringLiteral("保存"), QKeySequence::Save, SLOT(saveFile()));
    fileMenu->addSeparator();
    QAction* aExit = addAction(fileMenu, QStringLiteral("退出"), QKeySequence(), nullptr);
    connect(aExit, &QAction::triggered, this, &QWidget::close);

    // Edit menu
    QMenu* editMenu = m_menuBar->addMenu(QStringLiteral("编辑"));
    QAction* aFind = addAction(editMenu, QStringLiteral("查找示例"), QKeySequence::Find, nullptr);
    connect(aFind, &QAction::triggered, this, [this]() {
        showActivity(ExplorerPage);
        m_exampleSearch->setFocus();
        m_exampleSearch->selectAll();
    });

    // View menu
    QMenu* viewMenu = m_menuBar->addMenu(QStringLiteral("查看"));
    QAction* aExplorer = addAction(viewMenu, QStringLiteral("资源管理器"), QKeySequence(), nullptr);
    connect(aExplorer, &QAction::triggered, this, [this]() { showActivity(ExplorerPage); });
    QAction* aDebugView = addAction(viewMenu, QStringLiteral("运行和调试"), QKeySequence(), nullptr);
    connect(aDebugView, &QAction::triggered, this, [this]() { showActivity(DebugPage); });
    viewMenu->addSeparator();
    addAction(viewMenu, QStringLiteral("切换深色 / 浅色主题"), QKeySequence(), SLOT(toggleTheme()));

    // Run menu
    QMenu* runMenu = m_menuBar->addMenu(QStringLiteral("运行"));
    addAction(runMenu, QStringLiteral("编译并运行"), QKeySequence(Qt::Key_F5), SLOT(buildRun()));
    addAction(runMenu, QStringLiteral("仅编译"), QKeySequence(QStringLiteral("Ctrl+B")), SLOT(buildOnly()));
    addAction(runMenu, QStringLiteral("运行已生成程序"), QKeySequence(QStringLiteral("Ctrl+F5")), SLOT(runOnly()));
    addAction(runMenu, QStringLiteral("校验示例"), QKeySequence(QStringLiteral("Ctrl+Shift+V")), SLOT(verify()));

    // Debug menu
    QMenu* debugMenu = m_menuBar->addMenu(QStringLiteral("调试"));
    addAction(debugMenu, QStringLiteral("启动 / 继续"), QKeySequence(Qt::Key_F6), SLOT(debugStart()));
    addAction(debugMenu, QStringLiteral("单步跳过"), QKeySequence(Qt::Key_F10), SLOT(debugStepOver()));
    addAction(debugMenu, QStringLiteral("单步进入"), QKeySequence(Qt::Key_F11), SLOT(debugStepInto()));
    addAction(debugMenu, QStringLiteral("单步跳出"), QKeySequence(QStringLiteral("Shift+F11")), SLOT(debugStepOut()));
    addAction(debugMenu, QStringLiteral("停止"), QKeySequence(QStringLiteral("Shift+F5")), SLOT(debugStop()));

    // Help menu
    QMenu* helpMenu = m_menuBar->addMenu(QStringLiteral("帮助"));
    addAction(helpMenu, QStringLiteral("帮助文档"), QKeySequence(), SLOT(showHelp()));
    addAction(helpMenu, QStringLiteral("关于"), QKeySequence(), SLOT(about()));

    // Compact, icon-only tool buttons in the top bar.
    auto* topBar = m_root->findChild<QWidget*>(QStringLiteral("TopBar"));
    auto* topLayout = topBar ? qobject_cast<QHBoxLayout*>(topBar->layout()) : nullptr;
    if (topLayout) {
        auto addTool = [this, topLayout](const QString& tip, SvgIcons::Id id,
                                         bool primary, const char* slot) {
            auto* a = new QAction(tip, this);
            a->setProperty("svgId", static_cast<int>(id));
            if (slot) connect(a, SIGNAL(triggered(bool)), this, slot);
            auto* b = new QToolButton;
            b->setObjectName(primary ? QStringLiteral("PrimaryTool") : QStringLiteral("TopTool"));
            b->setDefaultAction(a);
            b->setIcon(SvgIcons::icon(id, QColor(primary ? QStringLiteral("#ffffff")
                                                         : QStringLiteral("#cccccc")), 14));
            b->setIconSize(QSize(14, 14));
            b->setToolTip(tip);
            b->setAutoRaise(true);
            b->setCursor(Qt::PointingHandCursor);
            topLayout->addWidget(b);
        };
        addTool(QStringLiteral("新建"), SvgIcons::Id::New, false, SLOT(newFile()));
        addTool(QStringLiteral("打开"), SvgIcons::Id::Open, false, SLOT(openFile()));
        addTool(QStringLiteral("保存"), SvgIcons::Id::Save, false, SLOT(saveFile()));
        addTool(QStringLiteral("编译并运行 (F5)"), SvgIcons::Id::Play, true, SLOT(buildRun()));
        addTool(QStringLiteral("仅编译 (Ctrl+B)"), SvgIcons::Id::Build, false, SLOT(buildOnly()));
        addTool(QStringLiteral("运行 (Ctrl+F5)"), SvgIcons::Id::Run, false, SLOT(runOnly()));
        addTool(QStringLiteral("校验示例"), SvgIcons::Id::Verify, false, SLOT(verify()));
        addTool(QStringLiteral("编译选项"), SvgIcons::Id::Settings, false, SLOT(onOptions()));
        addTool(QStringLiteral("切换主题"), SvgIcons::Id::Theme, false, SLOT(toggleTheme()));
    }

    // Dialect selector: place it at the far right of the top bar.
    if (topLayout) {
        m_dialectBox = new QComboBox;
        m_dialectBox->addItems({ QStringLiteral("Wei 27"), QStringLiteral("中文"), QStringLiteral("文言") });
        m_dialectBox->setToolTip(QStringLiteral("方言"));
        topLayout->addWidget(m_dialectBox);
        connect(m_dialectBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, &MainWindow::onDialectChanged);
    }
}

/* ---------------- theme ---------------- */

void MainWindow::applyTheme() {
    const QString light = QString::fromUtf8(R"CSS(
QWidget#Central { background: transparent; }
QWidget#RootCard { background: #ffffff; }
QWidget#RootCardMax { background: #ffffff; }
QWidget#TopBar { background: #dddddd; border-bottom: 1px solid #c6c6c6; }
QMenuBar#MainMenu { background: transparent; color: #333333; border: 0; }
QMenuBar#MainMenu::item { padding: 4px 9px; }
QMenuBar#MainMenu::item:selected { background: #c9c9c9; }
QWidget#ActivityBar { background: #e8e8e8; border-right: 1px solid #d0d0d0; }
QWidget#SideBar { background: #f3f3f3; border-right: 1px solid #dcdcdc; }
QWidget#EditorHost { background: #ffffff; }
QWidget#DebugToolbar { background: #f3f3f3; border-bottom: 1px solid #e0e0e0; }
QLabel#Breadcrumb { background: #ffffff; color: #6c6c6c; padding-left: 10px; font-size: 12px; border-bottom: 1px solid #ececec; }
QLabel#SectionHead { color: #6c6c6c; font-size: 11px; font-weight: bold; padding: 6px 8px 3px 10px; }
QLabel#Hint { color: #8b8b8b; font-size: 11px; }
QPushButton#ActivityButton { border: 0; border-left: 2px solid transparent; background: transparent; color: #6c6c6c; }
QPushButton#ActivityButton:checked { background: #ffffff; border-left: 2px solid #007acc; }
QPushButton#ActivityButton:hover { background: #eeeeee; }
QPushButton#DebugButton { border: 1px solid transparent; border-radius: 3px; background: transparent; color: #424242; font-size: 13px; }
QPushButton#DebugButton:hover { background: #e4e4e4; }
QPushButton#DebugButton:disabled { color: #bcbcbc; }
QToolButton#TopTool { border: 1px solid transparent; border-radius: 3px; padding: 3px; background: transparent; }
QToolButton#TopTool:hover { background: #c9c9c9; }
QToolButton#PrimaryTool { border: 1px solid transparent; border-radius: 3px; padding: 3px; background: #007acc; }
QToolButton#PrimaryTool:hover { background: #1f8fd2; }
QComboBox { border: 1px solid #c6c6c6; border-radius: 2px; padding: 2px 6px; background: #ffffff; color: #333333; min-width: 88px; }
QLineEdit#SideSearch { border: 1px solid #d0d0d0; border-radius: 2px; padding: 4px 7px; margin: 5px 6px; background: #ffffff; color: #333333; }
QLineEdit { border: 1px solid #d0d0d0; border-radius: 2px; padding: 3px 6px; background: #ffffff; color: #333333; }
QTabWidget::pane { border: 0; background: #ffffff; }
QTabBar::tab { background: #ececec; color: #6c6c6c; border: 0; padding: 5px 11px; font-size: 12px; }
QTabBar::tab:selected { background: #ffffff; color: #333333; }
QTabBar::tab:hover:!selected { background: #e2e2e2; }
QWidget#Panel QTabBar::tab { padding: 3px 10px; }
QListWidget, QTreeWidget { border: 0; background: transparent; color: #333333; font-size: 12px; }
QListWidget::item, QTreeWidget::item { padding: 2px 6px; border: 0; }
QListWidget::item:selected, QTreeWidget::item:selected { background: #cde6f7; color: #333333; }
QHeaderView::section { background: #f3f3f3; color: #6c6c6c; border: 0; padding: 3px 6px; font-size: 11px; }
QTextEdit, QPlainTextEdit { background: #ffffff; color: #333333; border: 0; font-size: 12px; }
QSplitter::handle { background: #dcdcdc; }
QSplitter::handle:horizontal { width: 2px; }
QSplitter::handle:vertical { height: 2px; }
QScrollBar:vertical, QScrollBar:horizontal { background: transparent; border: 0; }
QScrollBar:vertical { width: 10px; }
QScrollBar:horizontal { height: 10px; }
QScrollBar::handle { background: #c9c9c9; border-radius: 5px; min-height: 24px; min-width: 24px; }
QScrollBar::handle:hover { background: #adadad; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QMenu { background: #ffffff; border: 1px solid #c6c6c6; padding: 4px; color: #333333; }
QMenu::item { padding: 5px 24px; }
QMenu::item:selected { background: #cde6f7; }
)CSS");

    const QString dark = QString::fromUtf8(R"CSS(
QWidget#Central { background: transparent; }
QWidget#RootCard { background: #1e1e1e; }
QWidget#RootCardMax { background: #1e1e1e; }
QWidget#TopBar { background: #3c3c3c; border-bottom: 1px solid #2b2b2b; }
QMenuBar#MainMenu { background: transparent; color: #cccccc; border: 0; }
QMenuBar#MainMenu::item { padding: 4px 9px; }
QMenuBar#MainMenu::item:selected { background: #505050; }
QWidget#ActivityBar { background: #333333; border-right: 1px solid #2b2b2b; }
QWidget#SideBar { background: #252526; border-right: 1px solid #2b2b2b; }
QWidget#EditorHost { background: #1e1e1e; }
QWidget#DebugToolbar { background: #252526; border-bottom: 1px solid #2b2b2b; }
QLabel#Breadcrumb { background: #1e1e1e; color: #9d9d9d; padding-left: 10px; font-size: 12px; border-bottom: 1px solid #2b2b2b; }
QLabel#SectionHead { color: #9d9d9d; font-size: 11px; font-weight: bold; padding: 6px 8px 3px 10px; }
QLabel#Hint { color: #7d7d7d; font-size: 11px; }
QPushButton#ActivityButton { border: 0; border-left: 2px solid transparent; background: transparent; color: #858585; }
QPushButton#ActivityButton:checked { background: #252526; border-left: 2px solid #007acc; color: #d4d4d4; }
QPushButton#ActivityButton:hover { background: #2a2d2e; color: #c5c5c5; }
QPushButton#DebugButton { border: 1px solid transparent; border-radius: 3px; background: transparent; color: #c5c5c5; font-size: 13px; }
QPushButton#DebugButton:hover { background: #3c3c3c; }
QPushButton#DebugButton:disabled { color: #5a5a5a; }
QToolButton#TopTool { border: 1px solid transparent; border-radius: 3px; padding: 3px; background: transparent; }
QToolButton#TopTool:hover { background: #505050; }
QToolButton#PrimaryTool { border: 1px solid transparent; border-radius: 3px; padding: 3px; background: #0e639c; }
QToolButton#PrimaryTool:hover { background: #1177bb; }
QComboBox { border: 1px solid #3c3c3c; border-radius: 2px; padding: 2px 6px; background: #3c3c3c; color: #d4d4d4; min-width: 88px; }
QLineEdit#SideSearch { border: 1px solid #3c3c3c; border-radius: 2px; padding: 4px 7px; margin: 5px 6px; background: #3c3c3c; color: #d4d4d4; }
QLineEdit { border: 1px solid #3c3c3c; border-radius: 2px; padding: 3px 6px; background: #3c3c3c; color: #d4d4d4; }
QTabWidget::pane { border: 0; background: #1e1e1e; }
QTabBar::tab { background: #2d2d2d; color: #969696; border: 0; padding: 5px 11px; font-size: 12px; }
QTabBar::tab:selected { background: #1e1e1e; color: #ffffff; }
QTabBar::tab:hover:!selected { background: #383838; }
QWidget#Panel QTabBar::tab { padding: 3px 10px; }
QListWidget, QTreeWidget { border: 0; background: transparent; color: #d4d4d4; font-size: 12px; }
QListWidget::item, QTreeWidget::item { padding: 2px 6px; border: 0; }
QListWidget::item:selected, QTreeWidget::item:selected { background: #094771; color: #ffffff; }
QHeaderView::section { background: #252526; color: #9d9d9d; border: 0; padding: 3px 6px; font-size: 11px; }
QTextEdit, QPlainTextEdit { background: #1e1e1e; color: #d4d4d4; border: 0; font-size: 12px; }
QSplitter::handle { background: #2b2b2b; }
QSplitter::handle:horizontal { width: 2px; }
QSplitter::handle:vertical { height: 2px; }
QScrollBar:vertical, QScrollBar:horizontal { background: transparent; border: 0; }
QScrollBar:vertical { width: 10px; }
QScrollBar:horizontal { height: 10px; }
QScrollBar::handle { background: #424242; border-radius: 5px; min-height: 24px; min-width: 24px; }
QScrollBar::handle:hover { background: #585858; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QMenu { background: #252526; border: 1px solid #454545; padding: 4px; color: #d4d4d4; }
QMenu::item { padding: 5px 24px; }
QMenu::item:selected { background: #094771; }
)CSS");

    qApp->setStyleSheet(m_dark ? dark : light);
    m_titleBar->applyTheme(m_dark, foreground(), muted(), accent());
    refreshIcons();

    for (auto it = m_tabs.constBegin(); it != m_tabs.constEnd(); ++it) {
        auto* e = qobject_cast<CodeEditor*>(it.key());
        if (!e) continue;
        e->setDark(m_dark);
    }
    refreshFiles();
    refreshExamples();
    BuildResult keep;
    keep.diagnostics = m_lastDiagnostics;
    refreshProblems(keep);
}

void MainWindow::refreshIcons() {
    const qreal dpr = hidpi::dpr();
    const QColor c = muted();
    const QColor ac = accent();

    m_actExplorer->setIcon(SvgIcons::icon(SvgIcons::Id::Files, c, 18));
    m_actDebug->setIcon(SvgIcons::icon(SvgIcons::Id::Play, c, 18));

    const QVector<SvgIcons::Id> panelIds = {
        SvgIcons::Id::Problems, SvgIcons::Id::Output, SvgIcons::Id::Build,
        SvgIcons::Id::Code, SvgIcons::Id::Norm, SvgIcons::Id::Book,
        SvgIcons::Id::Pipeline, SvgIcons::Id::Help
    };
    for (int i = 0; i < m_panelTabs->count() && i < panelIds.size(); ++i)
        m_panelTabs->setTabIcon(i, SvgIcons::icon(panelIds.at(i), c, 13));

    for (int i = 0; i < m_editorTabs->count(); ++i)
        m_editorTabs->setTabIcon(i, SvgIcons::icon(SvgIcons::Id::Code, c, 13));

    // File / example / outline icons.
    for (int i = 0; i < m_fileList->count(); ++i) {
        QListWidgetItem* item = m_fileList->item(i);
        if (item && item->data(Qt::UserRole).isValid())
            item->setIcon(SvgIcons::icon(SvgIcons::Id::Code, ac, 14));
    }
    for (int i = 0; i < m_exampleList->count(); ++i) {
        QListWidgetItem* item = m_exampleList->item(i);
        if (!item || !item->data(Qt::UserRole).isValid()) continue;
        const bool expected = item->data(Qt::UserRole + 1).toBool();
        item->setIcon(SvgIcons::icon(expected ? SvgIcons::Id::Check : SvgIcons::Id::Code,
                                     expected ? QColor(QStringLiteral("#12805a")) : c, 14));
    }
    for (int i = 0; i < m_outlineList->count(); ++i) {
        QListWidgetItem* item = m_outlineList->item(i);
        if (item && item->data(Qt::UserRole).isValid())
            item->setIcon(SvgIcons::icon(SvgIcons::Id::Code, ac, 14));
    }
    for (int i = 0; i < m_problemList->count(); ++i) {
        QListWidgetItem* item = m_problemList->item(i);
        if (!item || !item->data(Qt::UserRole).isValid()) continue;
        const bool warning = item->data(Qt::UserRole + 1).toBool();
        item->setIcon(SvgIcons::icon(warning ? SvgIcons::Id::Warning : SvgIcons::Id::Error,
                                     warning ? QColor(QStringLiteral("#b87509"))
                                             : QColor(QStringLiteral("#d33d4c")), 14));
    }
    for (auto* button : m_root->findChildren<QToolButton*>()) {
        const QString name = button->objectName();
        if (name == QStringLiteral("TopTool") || name == QStringLiteral("PrimaryTool")) {
            if (QAction* a = button->defaultAction()) {
                const bool primary = name == QStringLiteral("PrimaryTool");
                // Preserve the icon id stored on the action.
                const int id = a->property("svgId").toInt();
                if (id >= 0 && id <= static_cast<int>(SvgIcons::Id::Rocket))
                    a->setIcon(SvgIcons::icon(static_cast<SvgIcons::Id>(id),
                                              primary ? QColor(QStringLiteral("#ffffff")) : c, 14));
            }
        }
    }
    Q_UNUSED(dpr);
    Q_UNUSED(ac);
}

void MainWindow::toggleTheme() {
    m_dark = !m_dark;
    applyTheme();
    saveSettings();
    setStatus(m_dark ? QStringLiteral("已切换深色主题") : QStringLiteral("已切换浅色主题"));
}

void MainWindow::configureDemo(int darkMode, int bottomTab, int sideTab) {
    if (darkMode >= 0) {
        const bool dark = (darkMode == 1);
        if (dark != m_dark) { m_dark = dark; applyTheme(); }
    }
    if (bottomTab >= 0 && bottomTab < m_panelTabs->count())
        m_panelTabs->setCurrentIndex(bottomTab);
    if (sideTab >= 0 && sideTab < m_sideStack->count())
        showActivity(sideTab);
}

/* ---------------- frameless window behaviour ---------------- */

void MainWindow::updateWindowShape() {
    if (!m_central || !m_root || !m_titleBar) return;
    const bool maximized = isMaximized();
    m_root->setObjectName(maximized ? QStringLiteral("RootCardMax") : QStringLiteral("RootCard"));
    m_root->style()->unpolish(m_root);
    m_root->style()->polish(m_root);
    // Native Windows rounded corners; maximised windows opt out.
    windowfx::applyNativeCorner(winId(), maximized);
    m_titleBar->setMaximized(maximized);
}

void MainWindow::toggleMaximized() {
    if (isMaximized()) showNormal();
    else showMaximized();
}

void MainWindow::showEvent(QShowEvent* event) {
    QMainWindow::showEvent(event);
    updateWindowShape();
}

void MainWindow::changeEvent(QEvent* event) {
    if (event->type() == QEvent::WindowStateChange) updateWindowShape();
    QMainWindow::changeEvent(event);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    // Frameless resize handles.
    if (!isMaximized() && event->type() == QEvent::MouseMove) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        const QPoint local = mapFromGlobal(mouse->globalPosition().toPoint());
        const int margin = 6;
        Qt::Edges edges;
        if (local.x() <= margin) edges |= Qt::LeftEdge;
        if (local.x() >= width() - margin) edges |= Qt::RightEdge;
        if (local.y() <= margin) edges |= Qt::TopEdge;
        if (local.y() >= height() - margin) edges |= Qt::BottomEdge;
        m_edge = edges;
        const bool horizontal = edges & (Qt::LeftEdge | Qt::RightEdge);
        const bool vertical = edges & (Qt::TopEdge | Qt::BottomEdge);
        if (horizontal && vertical)
            setCursor(((edges & Qt::LeftEdge) && (edges & Qt::TopEdge)) ||
                      ((edges & Qt::RightEdge) && (edges & Qt::BottomEdge))
                      ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
        else if (horizontal) setCursor(Qt::SizeHorCursor);
        else if (vertical) setCursor(Qt::SizeVerCursor);
        else unsetCursor();
    } else if (event->type() == QEvent::MouseButtonPress && !isMaximized() && m_edge) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton && windowHandle()
            && windowHandle()->startSystemResize(m_edge))
            return true;
    }
    Q_UNUSED(watched);
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::loadSettings() {
    QSettings settings(QStringLiteral("BlockFlow"), QStringLiteral("BlockFlow"));
    m_dark = settings.value(QStringLiteral("dark"), true).toBool();
    m_target = settings.value(QStringLiteral("target"), QStringLiteral("win64")).toString();
    m_checkFlag = settings.value(QStringLiteral("check"), QString()).toString();
    m_flags = settings.value(QStringLiteral("flags"), QStringList{ QStringLiteral("--verbose") }).toStringList();
    m_fontSize = settings.value(QStringLiteral("fontSize"), 10).toInt();
    m_savedGeometry = settings.value(QStringLiteral("geometry")).toByteArray();
}

void MainWindow::saveSettings() {
    QSettings settings(QStringLiteral("BlockFlow"), QStringLiteral("BlockFlow"));
    settings.setValue(QStringLiteral("dark"), m_dark);
    settings.setValue(QStringLiteral("target"), m_target);
    settings.setValue(QStringLiteral("check"), m_checkFlag);
    settings.setValue(QStringLiteral("flags"), m_flags);
    settings.setValue(QStringLiteral("fontSize"), m_fontSize);
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
}

void MainWindow::closeEvent(QCloseEvent* event) {
    bool dirty = false;
    for (auto it = m_tabs.constBegin(); it != m_tabs.constEnd(); ++it)
        if (it.value().dirty) dirty = true;
    if (dirty && QMessageBox::question(this, QStringLiteral("未保存的修改"),
            QStringLiteral("有文件尚未保存，仍要退出吗？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::No) {
        event->ignore();
        return;
    }
    saveSettings();
    event->accept();
}

/* ---------------- document handling ---------------- */

CodeEditor* MainWindow::editor() const {
    return qobject_cast<CodeEditor*>(m_editorTabs->currentWidget());
}

TabData* MainWindow::tabData() {
    CodeEditor* e = editor();
    if (!e || !m_tabs.contains(e)) return nullptr;
    return &m_tabs[e];
}

wei::Dialect MainWindow::guessDialect(const QString& name, const QString& code) {
    if (name.startsWith(QStringLiteral("zh_")) || code.contains(QStringLiteral("创建."))
        || code.contains(QStringLiteral("创建。"))) return wei::Dialect::Chinese;
    if (name.startsWith(QStringLiteral("wy_")) || code.contains(QStringLiteral("吾有"))
        || code.contains(QStringLiteral("書之"))) return wei::Dialect::Classical;
    return wei::Dialect::Wei27;
}

void MainWindow::openDocument(const QString& name, const QString& scope, const QString& content,
                              wei::Dialect dialect, const ExampleEntry* example) {
    for (auto it = m_tabs.begin(); it != m_tabs.end(); ++it) {
        if (it.value().name != name || it.value().scope != scope) continue;
        auto* existing = qobject_cast<CodeEditor*>(it.key());
        existing->setPlainText(content);
        existing->setDialect(dialect);
        existing->document()->setModified(false);
        it.value().dirty = false;
        if (example) {
            it.value().hasExpected = example->hasExpected;
            it.value().expected = example->expected;
            it.value().expectedExit = example->exitCode;
            it.value().stdinText = example->stdinText;
        }
        m_editorTabs->setCurrentWidget(existing);
        if (m_dialectBox) {
            QSignalBlocker blocker(m_dialectBox);
            m_dialectBox->setCurrentIndex(static_cast<int>(dialect));
        }
        m_titleBar->setDocument(name);
        refreshOutline();
        return;
    }

    auto* e = new CodeEditor(this);
    e->setPlainText(content);
    e->setFontSize(m_fontSize);
    e->setDialect(dialect);
    e->setDark(m_dark);
    e->document()->setModified(false);

    TabData data;
    data.name = name;
    data.scope = scope;
    data.dialect = dialect;
    if (example) {
        data.hasExpected = example->hasExpected;
        data.expected = example->expected;
        data.expectedExit = example->exitCode;
        data.stdinText = example->stdinText;
    }
    m_tabs.insert(e, data);
    const int index = m_editorTabs->addTab(e, name);
    m_editorTabs->setTabIcon(index, SvgIcons::icon(SvgIcons::Id::Code, muted(), 13));
    m_editorTabs->setCurrentIndex(index);
    m_titleBar->setDocument(name);
    m_breadcrumb->setText(name);
    m_statusBar->setDialect(QString::fromUtf8(wei::dialectName(dialect)));
    m_statusBar->setDocumentInfo(content.count(QLatin1Char('\n')) + 1, content.size());

    if (m_dialectBox) {
        QSignalBlocker blocker(m_dialectBox);
        m_dialectBox->setCurrentIndex(static_cast<int>(dialect));
    }
    connect(e, &CodeEditor::cursorChanged, this, &MainWindow::onCursorChanged);
    connect(e, &CodeEditor::saveRequested, this, &MainWindow::saveFile);
    connect(e, &CodeEditor::breakpointsChanged, this, &MainWindow::onBreakpointsChanged);
    connect(e->document(), &QTextDocument::contentsChanged, this, [this, e]() {
        if (!m_tabs.contains(e) || m_editorTabs->currentWidget() != e) return;
        const QString text = e->toPlainText();
        m_statusBar->setDocumentInfo(text.count(QLatin1Char('\n')) + 1, text.size());
        if (m_debugger && !m_debugger->isActive()) m_debugger->loadSource(text);
    });
    connect(e->document(), &QTextDocument::modificationChanged, this,
            [this, e](bool modified) {
                if (!m_tabs.contains(e)) return;
                m_tabs[e].dirty = modified;
                const int i = m_editorTabs->indexOf(e);
                if (i >= 0)
                    m_editorTabs->setTabText(i, m_tabs[e].name + (modified ? QStringLiteral(" *") : QString()));
            });

    if (m_debugger && !m_debugger->isActive()) m_debugger->loadSource(content);
    m_debugger->setBreakpoints(e->breakpoints());
    onDebugUpdated();
    refreshOutline();
}

void MainWindow::onTabChanged(int index) {
    auto* e = qobject_cast<CodeEditor*>(m_editorTabs->widget(index));
    if (!e) return;
    if (m_dialectBox) {
        QSignalBlocker blocker(m_dialectBox);
        m_dialectBox->setCurrentIndex(static_cast<int>(e->dialect()));
    }
    const TabData data = m_tabs.value(e);
    m_titleBar->setDocument(data.name);
    m_breadcrumb->setText(data.name);
    m_statusBar->setDialect(QString::fromUtf8(wei::dialectName(e->dialect())));
    m_statusBar->setDocumentInfo(e->toPlainText().count(QLatin1Char('\n')) + 1,
                                 e->toPlainText().size());
    if (data.hasExpected) {
        m_exampleInfo->setText(QStringLiteral("%1\n方言 %2 · 预期退出码 %3\n预期输出：%4")
            .arg(data.name).arg(QString::fromUtf8(wei::dialectKey(data.dialect)))
            .arg(data.expectedExit).arg(data.expected));
    }
    e->setDiagnostics(m_lastBuiltFile == data.name ? m_lastDiagnostics : QVector<wei::Diagnostic>());
    if (m_debugger && !m_debugger->isActive()) m_debugger->loadSource(e->toPlainText());
    m_debugger->setBreakpoints(e->breakpoints());
    e->setDebugLine(m_debugger->currentLine());
    onDebugUpdated();
    refreshOutline();
    onCursorChanged(e->textCursor().blockNumber() + 1, e->textCursor().columnNumber() + 1);
}

void MainWindow::onTabClose(int index) {
    auto* e = qobject_cast<CodeEditor*>(m_editorTabs->widget(index));
    if (!e) return;
    if (m_tabs.contains(e) && m_tabs.value(e).dirty) {
        if (QMessageBox::question(this, QStringLiteral("关闭文件"),
                QStringLiteral("文件尚未保存，仍要关闭吗？"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::No) return;
    }
    m_tabs.remove(e);
    m_editorTabs->removeTab(index);
    e->deleteLater();
    if (m_editorTabs->count() == 0)
        openDocument(QStringLiteral("hello.wei"), QStringLiteral("workspace"),
                     fromCore(wei::snippets().front().text), wei::Dialect::Wei27, nullptr);
}

void MainWindow::onDialectChanged(int index) {
    auto* e = editor();
    TabData* data = tabData();
    if (!e || !data) return;
    const auto dialect = static_cast<wei::Dialect>(index);
    e->setDialect(dialect);
    data->dialect = dialect;
    m_statusBar->setDialect(QString::fromUtf8(wei::dialectName(dialect)));
    setStatus(QStringLiteral("方言：") + QString::fromUtf8(wei::dialectName(dialect)));
}

void MainWindow::onCursorChanged(int line, int col) {
    m_statusBar->setPosition(line, col);
}

void MainWindow::newFile() {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("新建文件"),
        QStringLiteral("文件名（.wei）："), QLineEdit::Normal, QStringLiteral("untitled.wei"), &ok);
    if (!ok || name.isEmpty()) return;
    if (!name.endsWith(QStringLiteral(".wei"), Qt::CaseInsensitive)) name += QStringLiteral(".wei");
    QStringList labels;
    for (const auto& s : wei::snippets()) labels << fromCore(s.label);
    const QString picked = QInputDialog::getItem(this, QStringLiteral("起始模板"),
        QStringLiteral("选择模板："), labels, 0, false, &ok);
    if (!ok) return;
    const int index = qMax(0, labels.indexOf(picked));
    const wei::Snippet& sn = wei::snippets().at(index);
    const QString text = fromCore(sn.text);
    openDocument(name, QStringLiteral("workspace"), text, sn.dialect, nullptr);
    QString error;
    if (!m_compiler->saveFile(name, text, &error)) setStatus(error, true);
    refreshFiles();
    setStatus(QStringLiteral("已创建 ") + name);
}

void MainWindow::openFile() {
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("打开 .wei 文件"),
        m_compiler->workspace(), QStringLiteral("Wei 源码 (*.wei);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { setStatus(file.errorString(), true); return; }
    const QString content = QString::fromUtf8(file.readAll());
    file.close();
    const QString name = QFileInfo(path).fileName();
    const QString scope = QDir(QFileInfo(path).canonicalPath()).canonicalPath()
        == QDir(m_compiler->workspace()).canonicalPath() ? QStringLiteral("workspace") : QStringLiteral("external");
    openDocument(name, scope, content, guessDialect(name, content), nullptr);
    setStatus(QStringLiteral("已打开 ") + name);
}

void MainWindow::saveFile() {
    auto* e = editor();
    TabData* data = tabData();
    if (!e || !data) return;
    QString error;
    if (m_compiler->saveFile(data->name, e->toPlainText(), &error)) {
        e->document()->setModified(false);
        data->dirty = false;
        data->scope = QStringLiteral("workspace");
        refreshFiles();
        setStatus(QStringLiteral("已保存 ") + data->name);
    } else {
        setStatus(error, true);
    }
}

/* ---------------- lists ---------------- */

void MainWindow::refreshFiles() {
    m_fileList->clear();
    const QStringList files = m_compiler->workspaceFiles();
    for (const QString& name : files) {
        auto* item = new QListWidgetItem(name);
        item->setIcon(SvgIcons::icon(SvgIcons::Id::Code, accent(), 14));
        item->setData(Qt::UserRole, name);
        m_fileList->addItem(item);
    }
    if (files.isEmpty()) {
        auto* item = new QListWidgetItem(QStringLiteral("（工作区为空，按 Ctrl+S 保存）"));
        item->setFlags(Qt::NoItemFlags);
        m_fileList->addItem(item);
    }
}

void MainWindow::refreshExamples() {
    m_exampleList->clear();
    const QString filter = m_exampleSearch->text().toLower();
    struct Group { const char* label; wei::Dialect dialect; };
    const Group groups[] = {
        { "Wei 27 · 标准方言", wei::Dialect::Wei27 },
        { "中文方言", wei::Dialect::Chinese },
        { "文言方言", wei::Dialect::Classical }
    };
    for (const Group& group : groups) {
        QList<ExampleEntry> matches;
        for (const ExampleEntry& e : m_compiler->examples())
            if (e.dialect == group.dialect &&
                (filter.isEmpty() || e.file.toLower().contains(filter)
                 || QString::fromUtf8(wei::dialectKey(e.dialect)).contains(filter)))
                matches.append(e);
        if (matches.isEmpty()) continue;
        auto* header = new QListWidgetItem(QString::fromUtf8(group.label)
            + QStringLiteral("  ·  ") + QString::number(matches.size()));
        header->setFlags(Qt::NoItemFlags);
        header->setForeground(muted());
        m_exampleList->addItem(header);
        for (const ExampleEntry& e : matches) {
            auto* item = new QListWidgetItem(e.file);
            const QColor color = e.hasExpected ? QColor(QStringLiteral("#12805a")) : muted();
            item->setIcon(SvgIcons::icon(e.hasExpected ? SvgIcons::Id::Check : SvgIcons::Id::Code,
                                         color, 14));
            item->setData(Qt::UserRole, e.file);
            item->setData(Qt::UserRole + 1, e.hasExpected);
            m_exampleList->addItem(item);
        }
    }
}

void MainWindow::onExampleSearch(const QString&) { refreshExamples(); }

void MainWindow::onExampleActivated(QListWidgetItem* item) {
    const QString file = item->data(Qt::UserRole).toString();
    if (file.isEmpty()) return;
    ExampleEntry entry;
    bool found = false;
    for (const ExampleEntry& e : m_compiler->examples())
        if (e.file == file) { entry = e; found = true; break; }
    if (!found) return;
    const QString content = m_compiler->readFile(QStringLiteral("example"), file);
    openDocument(file, QStringLiteral("example"), content, entry.dialect, &entry);
    m_exampleInfo->setText(QStringLiteral("%1\n方言 %2 · 预期退出码 %3\n预期输出：%4")
        .arg(file).arg(QString::fromUtf8(wei::dialectKey(entry.dialect)))
        .arg(entry.exitCode).arg(entry.hasExpected ? entry.expected : QStringLiteral("（无）")));
    m_stdinEdit->setText(entry.stdinText.trimmed());
    setStatus(QStringLiteral("已打开示例 ") + file);
}

void MainWindow::onFileActivated(QListWidgetItem* item) {
    const QString name = item->data(Qt::UserRole).toString();
    if (name.isEmpty()) return;
    const QString content = m_compiler->readFile(QStringLiteral("workspace"), name);
    openDocument(name, QStringLiteral("workspace"), content, guessDialect(name, content), nullptr);
    setStatus(QStringLiteral("已打开 ") + name);
}

void MainWindow::refreshOutline() {
    m_outlineList->clear();
    auto* e = editor();
    if (!e) return;
    for (const auto& symbol : wei::outline(toCore(e->toPlainText()))) {
        auto* item = new QListWidgetItem(fromCore(symbol.name)
            + QStringLiteral("   :") + QString::number(symbol.line));
        item->setIcon(SvgIcons::icon(SvgIcons::Id::Code, accent(), 14));
        item->setData(Qt::UserRole, symbol.line);
        m_outlineList->addItem(item);
    }
    if (m_outlineList->count() == 0) {
        auto* item = new QListWidgetItem(QStringLiteral("（未发现 create.mod / part 声明）"));
        item->setFlags(Qt::NoItemFlags);
        m_outlineList->addItem(item);
    }
}

void MainWindow::onOutlineActivated(QListWidgetItem* item) {
    const int line = item->data(Qt::UserRole).toInt();
    if (line > 0 && editor()) editor()->jumpTo(line, 1);
}

void MainWindow::onCodeActivated(QListWidgetItem* item) {
    const QString code = item->data(Qt::UserRole).toString();
    if (code.isEmpty()) return;
    m_explainView->setPlainText(m_compiler->explain(code));
}

void MainWindow::onProblemActivated(QListWidgetItem* item) {
    const int index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= m_lastDiagnostics.size()) return;
    const wei::Diagnostic& d = m_lastDiagnostics.at(index);
    if (d.line > 0 && editor()) editor()->jumpTo(d.line, d.col > 0 ? d.col : 1);
    else m_panelTabs->setCurrentIndex(BuildTab);
}

/* ---------------- build / run ---------------- */

BuildRequest MainWindow::makeRequest(int mode) {
    BuildRequest request;
    TabData* data = tabData();
    auto* e = editor();
    if (!data || !e) return request;
    request.filename = data->name;
    request.code = e->toPlainText();
    request.dialect = data->dialect;
    request.target = m_target;
    request.flags = m_flags;
    if (!m_checkFlag.isEmpty()) request.flags << m_checkFlag;
    request.mode = mode;
    QString input = m_stdinEdit->text();
    if (input.isEmpty()) input = data->stdinText;
    else if (!input.endsWith(QLatin1Char('\n'))) input += QLatin1Char('\n');
    request.stdinText = input;
    if (mode == 3 && data->hasExpected) {
        request.hasExpected = true;
        request.expected = data->expected;
        request.expectedExit = data->expectedExit;
    }
    return request;
}

void MainWindow::doBuild(int mode) {
    if (m_busy || !editor()) return;
    TabData* data = tabData();
    if (mode == 3 && (!data || !data->hasExpected)) {
        setStatus(QStringLiteral("当前文件不是示例清单中的程序，无法自动校验"), true);
        m_panelTabs->setCurrentIndex(CodesTab);
        return;
    }
    m_busy = true;
    m_statusBar->setBusy(true);
    setStatus(mode == 2 ? QStringLiteral("运行中…") : QStringLiteral("编译中…"));
    m_compiler->build(makeRequest(mode));
}

void MainWindow::buildRun() { doBuild(1); }
void MainWindow::buildOnly() { doBuild(0); }
void MainWindow::runOnly() { doBuild(2); }
void MainWindow::verify() { doBuild(3); }

void MainWindow::onBuildFinished() {
    m_busy = false;
    m_statusBar->setBusy(false);
    showResult(m_compiler->lastResult());
}

void MainWindow::setStatus(const QString& text, bool bad) {
    m_statusBar->setMessage(text, bad);
}

void MainWindow::refreshProblems(const BuildResult& result) {
    m_problemList->clear();
    m_lastDiagnostics = result.diagnostics;
    int errors = 0;
    int warnings = 0;

    if (result.diagnostics.isEmpty()) {
        auto* item = new QListWidgetItem(QStringLiteral("✓  没有诊断信息，代码看起来很干净"));
        item->setFlags(Qt::NoItemFlags);
        m_problemList->addItem(item);
    } else {
        for (int i = 0; i < result.diagnostics.size(); ++i) {
            const wei::Diagnostic& d = result.diagnostics.at(i);
            const bool warning = d.severity == QStringLiteral("warning");
            if (warning) ++warnings; else ++errors;
            QString location;
            if (!d.file.empty()) location += QFileInfo(fromCore(d.file)).fileName();
            if (d.line > 0) location += QStringLiteral(":%1:%2").arg(d.line).arg(d.col);
            QString text = fromCore(d.message);
            if (!d.code.empty()) text += QStringLiteral("   [") + fromCore(d.code) + QStringLiteral("]");
            if (!location.isEmpty()) text += QStringLiteral("\n    ") + location;
            if (!d.help.empty()) text += QStringLiteral("\n    help: ") + fromCore(d.help.front());
            if (!d.stage.empty()) text += QStringLiteral("\n    阶段: ") + fromCore(d.stage);
            auto* item = new QListWidgetItem(text);
            const QColor color = warning ? QColor(QStringLiteral("#b87509")) : QColor(QStringLiteral("#d33d4c"));
            item->setIcon(SvgIcons::icon(warning ? SvgIcons::Id::Warning : SvgIcons::Id::Error, color, 14));
            item->setData(Qt::UserRole, i);
            item->setData(Qt::UserRole + 1, warning);
            m_problemList->addItem(item);
        }
    }
    m_statusBar->setProblems(errors, warnings);
}

void MainWindow::showResult(const BuildResult& result) {
    m_commandLabel->setText(result.command.isEmpty()
        ? QStringLiteral("（仅运行，跳过编译）") : result.command);
    QStringList log;
    if (!result.stdoutText.isEmpty()) log << QStringLiteral("── stdout ──\n") + result.stdoutText;
    if (!result.stderrText.isEmpty()) log << QStringLiteral("── stderr / 诊断 ──\n") + result.stderrText;
    if (log.isEmpty()) log << (result.command.isEmpty()
        ? QStringLiteral("（仅运行已有程序，跳过编译）") : QStringLiteral("（编译器无输出）"));
    if (!result.command.isEmpty())
        log << QStringLiteral("\n退出码 %1 · 耗时 %2 ms").arg(result.exitCode).arg(result.buildMs);
    m_buildLog->setPlainText(log.join(QStringLiteral("\n\n")));
    m_normView->setPlainText(result.normalized.isEmpty()
        ? QStringLiteral("（本次未生成 -emit-norm 文件；wei27 源码下编译器不输出改写结果）")
        : result.normalized);
    if (!result.command.isEmpty()) m_statusBar->setBuildTime(result.buildMs);

    m_lastBuiltFile = tabData() ? tabData()->name : QString();
    refreshProblems(result);
    if (editor()) editor()->setDiagnostics(result.diagnostics);

    QStringList meta;
    meta << (result.ok ? QStringLiteral("编译成功") : QStringLiteral("编译失败"));
    if (!result.command.isEmpty()) meta << QStringLiteral("编译 %1 ms").arg(result.buildMs);
    if (result.hasRun) {
        meta << QStringLiteral("运行 %1 ms").arg(result.runMs)
             << QStringLiteral("退出码 %1").arg(result.runExitCode);
        QString output = result.runStdout;
        if (!result.runStderr.isEmpty())
            output += (output.isEmpty() ? QString() : QStringLiteral("\n"))
                + QStringLiteral("── stderr ──\n") + result.runStderr;
        if (result.runTimedOut) output += QStringLiteral("\n[运行超时，已终止]");
        m_outputView->setPlainText(output.isEmpty() ? QStringLiteral("（程序没有输出）") : output);
        if (result.matchChecked) {
            meta << (result.match ? QStringLiteral("✓ 校验通过") : QStringLiteral("✗ 与预期输出不符"));
            if (!result.match)
                m_outputView->append(QStringLiteral("\n── 预期输出 ──\n") + result.expected);
        }
    } else {
        m_outputView->setPlainText(result.ok
            ? QStringLiteral("（本次只编译，未运行）")
            : QStringLiteral("编译未通过，没有可运行的程序。"));
    }
    m_runMeta->setText(meta.join(QStringLiteral("   ·   ")));

    const bool failed = !result.ok || (result.hasRun && result.matchChecked && !result.match)
        || (result.hasRun && result.runStderr.contains(QStringLiteral("No executable")));
    if (!result.ok && !result.diagnostics.isEmpty()) m_panelTabs->setCurrentIndex(ProblemsTab);
    else if (result.hasRun) m_panelTabs->setCurrentIndex(OutputTab);
    else m_panelTabs->setCurrentIndex(BuildTab);

    QString status = result.ok ? QStringLiteral("构建成功") : QStringLiteral("构建失败");
    if (result.hasRun && result.matchChecked && result.match) status = QStringLiteral("示例校验通过");
    if (result.hasRun && result.matchChecked && !result.match) status = QStringLiteral("校验未通过");
    if (result.command.isEmpty() && result.ok) status = QStringLiteral("运行完成");
    setStatus(status, failed);
}

/* ---------------- debugging ---------------- */

void MainWindow::showActivity(int index) {
    if (index < 0 || index >= m_sideStack->count()) return;
    m_sideStack->setCurrentIndex(index);
    m_actExplorer->setChecked(index == ExplorerPage);
    m_actDebug->setChecked(index == DebugPage);
}

void MainWindow::debugStart() {
    auto* e = editor();
    if (!e) { setStatus(QStringLiteral("没有打开的源文件"), true); return; }
    m_debugger->loadSource(e->toPlainText());
    m_debugger->setBreakpoints(e->breakpoints());
    showActivity(DebugPage);
    m_debugger->start();
}

void MainWindow::debugStepOver() {
    auto* e = editor();
    if (!e) return;
    if (!m_debugger->isActive()) {
        m_debugger->loadSource(e->toPlainText());
        m_debugger->setBreakpoints(e->breakpoints());
        showActivity(DebugPage);
    }
    m_debugger->stepOver();
}

void MainWindow::debugStepInto() {
    auto* e = editor();
    if (!e) return;
    if (!m_debugger->isActive()) {
        m_debugger->loadSource(e->toPlainText());
        m_debugger->setBreakpoints(e->breakpoints());
        showActivity(DebugPage);
    }
    m_debugger->stepInto();
}

void MainWindow::debugStepOut() { m_debugger->stepOut(); }

void MainWindow::debugStop() { m_debugger->stop(); }

void MainWindow::onDebugLine(int line) {
    if (auto* e = editor()) e->setDebugLine(line);
}

void MainWindow::onDebugState(bool active) {
    m_dbgStop->setEnabled(active);
    setStatus(active ? QStringLiteral("调试中（源码级模拟）") : QStringLiteral("调试已停止"));
}

void MainWindow::onDebugOutput(const QString& text) {
    m_debugConsole->append(text);
}

void MainWindow::onDebugUpdated() {
    // Variables
    m_debugVars->clear();
    for (const auto& v : m_debugger->variables()) {
        auto* item = new QTreeWidgetItem({ v.name, v.value });
        m_debugVars->addTopLevelItem(item);
    }
    // Call stack
    m_debugStack->clear();
    const QStringList stack = m_debugger->callStack();
    if (stack.isEmpty())
        m_debugStack->addItem(QStringLiteral("（无活动帧）"));
    else
        m_debugStack->addItems(stack);
    // Breakpoints
    onBreakpointsChanged();
}

void MainWindow::onBreakpointsChanged() {
    m_debugBreakpoints->clear();
    auto* e = editor();
    if (!e) return;
    const QSet<int> lines = e->breakpoints();
    m_debugger->setBreakpoints(lines);
    QStringList sorted;
    for (int line : lines) sorted << QString::number(line);
    std::sort(sorted.begin(), sorted.end());
    if (sorted.isEmpty())
        m_debugBreakpoints->addItem(QStringLiteral("（无断点 · F2 或点击行号槽添加）"));
    else
        for (const QString& line : sorted)
            m_debugBreakpoints->addItem(QStringLiteral("行 ") + line);
}

/* ---------------- options / help ---------------- */

void MainWindow::onOptions() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("编译选项"));
    dialog.resize(440, 360);
    auto* layout = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout;
    layout->addLayout(form);

    auto* target = new QComboBox;
    target->addItems({ QStringLiteral("win64（本机可运行）"), QStringLiteral("linux64（生成 ELF）") });
    target->setCurrentIndex(m_target == QStringLiteral("linux64") ? 1 : 0);
    form->addRow(QStringLiteral("目标平台"), target);

    auto* check = new QComboBox;
    check->addItems({ QStringLiteral("standard（默认）"), QStringLiteral("-check:none"),
                      QStringLiteral("-check:min"), QStringLiteral("-check:standard"),
                      QStringLiteral("-check:full") });
    check->setCurrentText(m_checkFlag.isEmpty() ? QStringLiteral("standard（默认）") : m_checkFlag);
    form->addRow(QStringLiteral("检查强度"), check);

    auto* fontBox = new QComboBox;
    for (int size = 9; size <= 18; ++size) fontBox->addItem(QString::number(size) + QStringLiteral(" pt"));
    fontBox->setCurrentIndex(qBound(0, m_fontSize - 9, fontBox->count() - 1));
    form->addRow(QStringLiteral("编辑器字号"), fontBox);

    struct FlagBox { const char* flag; const char* label; };
    const FlagBox boxes[] = {
        { "--verbose", "--verbose  打印 8 个编译阶段" },
        { "-no-opt", "-no-opt  关闭编译期优化" },
        { "-g", "-g  生成调试信息" },
        { "-ir", "-ir  实验性 IR 后端" },
        { "-wide", "-wide  128 位宽算术（实验性）" },
        { "-no-error-trace", "-no-error-trace  关闭 ? 传播链打印" },
    };
    QVector<QCheckBox*> checks;
    for (const FlagBox& b : boxes) {
        auto* box = new QCheckBox(QString::fromUtf8(b.label));
        box->setChecked(m_flags.contains(QString::fromUtf8(b.flag)));
        form->addRow(QString(), box);
        checks.append(box);
    }
    auto* compilerRow = new QWidget;
    auto* compilerLayout = new QHBoxLayout(compilerRow);
    compilerLayout->setContentsMargins(0, 0, 0, 0);
    auto* compilerEdit = new QLineEdit(m_compiler->mtgPath());
    compilerEdit->setPlaceholderText(QStringLiteral("mtg.exe 所在目录"));
    auto* browseButton = new QPushButton(QStringLiteral("浏览…"));
    compilerLayout->addWidget(compilerEdit, 1);
    compilerLayout->addWidget(browseButton);
    form->addRow(QStringLiteral("编译器"), compilerRow);
    connect(browseButton, &QPushButton::clicked, compilerRow, [compilerEdit, compilerRow]() {
        const QString picked = QFileDialog::getOpenFileName(
            compilerRow, QStringLiteral("选择 mtg.exe"), compilerEdit->text(),
            QStringLiteral("MTG 编译器 (mtg.exe mtg);;所有文件 (*.*)"));
        if (!picked.isEmpty())
            compilerEdit->setText(QFileInfo(picked).absolutePath());
    });

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) return;
    m_target = target->currentIndex() == 1 ? QStringLiteral("linux64") : QStringLiteral("win64");
    const QString chosen = check->currentText();
    m_checkFlag = chosen.startsWith(QStringLiteral("-check")) ? chosen : QString();
    m_flags.clear();
    for (int i = 0; i < checks.size(); ++i)
        if (checks.at(i)->isChecked()) m_flags << QString::fromUtf8(boxes[i].flag);
    m_fontSize = fontBox->currentIndex() + 9;
    for (auto it = m_tabs.constBegin(); it != m_tabs.constEnd(); ++it)
        if (auto* e = qobject_cast<CodeEditor*>(it.key())) e->setFontSize(m_fontSize);
    m_statusBar->setTarget(m_target);
    saveSettings();
    setStatus(QStringLiteral("编译选项已更新"));

    // Persist the compiler root so the IDE never has to ask again on startup.
    const QString compilerRoot = compilerEdit->text().trimmed();
    if (!compilerRoot.isEmpty()) {
        QSettings settings(QStringLiteral("BlockFlow"), QStringLiteral("BlockFlow"));
        settings.setValue(QStringLiteral("compilerRoot"), compilerRoot);
        m_compiler->configure(compilerRoot);
        m_statusBar->setCompiler(m_compiler->version().section(QStringLiteral(" - "), 0, 0));
        setStatus(m_compiler->available() ? QStringLiteral("编译器已就绪")
                                          : QStringLiteral("该目录下未找到 mtg.exe"),
                  !m_compiler->available());
    }
}

void MainWindow::showHelp() { m_panelTabs->setCurrentIndex(HelpTab); }

void MainWindow::about() {
    QMessageBox::about(this, QStringLiteral("关于 BlockFlow"),
        QStringLiteral("<h3>%1</h3>"
                       "<p><b>%2</b></p>"
                       "<p>构建日期：%3<br>编译器内核：%4</p>"
                       "<p>VS Code 风格的 Wei / MTG 语言 IDE，基于 Qt 6 Widgets。<br>"
                       "调试为源码级模拟调试（mtg 不暴露调试协议）。</p>"
                       "<p>编译器路径：%5<br>工作区：%6</p>")
        .arg(releaseInfo::fullName(),
             QString::fromLatin1(releaseInfo::channel),
             QString::fromLatin1(releaseInfo::build),
             m_compiler->version().isEmpty()
                 ? QStringLiteral("未检测到") : m_compiler->version(),
             m_compiler->mtgPath(), m_compiler->workspace()));
}
