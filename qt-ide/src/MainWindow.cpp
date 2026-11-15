#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenuBar>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStatusBar>
#include <QString>
#include <QTabWidget>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolBar>
#include <QVBoxLayout>

namespace {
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
const char* kHelpHtml = R"HTML(
<h3>Wei Studio · 维语言原生 IDE</h3>
<p>基于 Qt 6 Widgets 与仓库自带的 MTG 编译器，全程本机运行，无网络请求。</p>
<h4>快捷键</h4>
<table>
<tr><td><b>F5</b></td><td>编译并运行</td></tr>
<tr><td><b>Ctrl+B</b></td><td>仅编译</td></tr>
<tr><td><b>Ctrl+F5</b></td><td>运行已生成程序</td></tr>
<tr><td><b>Ctrl+S</b></td><td>保存到 ide/workspace/</td></tr>
<tr><td><b>Ctrl+Space</b></td><td>代码补全</td></tr>
<tr><td><b>Ctrl+/</b></td><td>注释 / 取消注释</td></tr>
<tr><td><b>Tab / Shift+Tab</b></td><td>缩进 / 反缩进</td></tr>
</table>
<h4>工作流程</h4>
<ol>
<li>左侧「示例」打开 41 个官方示例，或「新建」写一份 .wei。</li>
<li>顶部下拉框切换方言：Wei 27 / 中文 / 文言；不同方言会传给 -std。</li>
<li>按 F5：调用 mtg build 生成原生程序，再运行并捕获 stdout/stderr。</li>
<li>报错时切到「问题」面板，双击条目跳到出错行列；点「错误码手册」查 mtg explain。</li>
<li>「规范化源码」展示 -emit-norm 的方言改写结果（仅中文/文言会生成）。</li>
<li>「校验示例」按 manifest.json 比对预期输出与退出码。</li>
</ol>
<p>编译选项里可切换 win64 / linux64、-check 强度、--verbose、-no-opt、-g、-ir、-wide 等。</p>
)HTML";
} // namespace

MainWindow::MainWindow(const QString& repoRoot, QWidget* parent)
    : QMainWindow(parent), m_repoRoot(repoRoot) {
    m_compiler = new Compiler(this);
    if (!m_compiler->configure(repoRoot)) {
        QMessageBox::warning(this, QStringLiteral("Wei Studio"),
            QStringLiteral("未找到 mtg 编译器。请在仓库根目录放置 mtg.exe，或设置 WEI_MTG 环境变量。"));
    }
    loadSettings();
    createUi();
    createActions();
    applyTheme();
    refreshFiles();
    refreshExamples();

    QString start;
    if (m_compiler->workspaceFiles().contains(QStringLiteral("hello.wei")))
        start = m_compiler->readFile(QStringLiteral("workspace"), QStringLiteral("hello.wei"));
    if (start.isEmpty()) start = fromCore(wei::snippets().front().text);
    openDocument(QStringLiteral("hello.wei"), QStringLiteral("workspace"), start,
                 wei::Dialect::Wei27, nullptr);
    setStatus(m_compiler->available() ? m_compiler->version() : QStringLiteral("编译器不可用"),
              !m_compiler->available());
}

/* ---------------- UI construction ---------------- */

void MainWindow::createUi() {
    setWindowTitle(QStringLiteral("Wei Studio · 维语言 IDE"));
    resize(1280, 820);

    auto* vertical = new QSplitter(Qt::Vertical, this);
    setCentralWidget(vertical);
    auto* horizontal = new QSplitter(Qt::Horizontal, vertical);
    vertical->addWidget(horizontal);

    m_sideTabs = new QTabWidget(horizontal);
    m_sideTabs->setMinimumWidth(200);
    m_sideTabs->setMaximumWidth(360);

    // Files page
    auto* filesPage = new QWidget;
    auto* filesLayout = new QVBoxLayout(filesPage);
    filesLayout->setContentsMargins(6, 6, 6, 6);
    filesLayout->setSpacing(4);
    filesLayout->addWidget(new QLabel(QStringLiteral("工作区 .wei")));
    m_fileList = new QListWidget;
    filesLayout->addWidget(m_fileList, 1);
    auto* fileHint = new QLabel(QStringLiteral("保存位置：ide/workspace/"));
    fileHint->setWordWrap(true);
    filesLayout->addWidget(fileHint);
    m_sideTabs->addTab(filesPage, QStringLiteral("文件"));

    // Examples page
    auto* examplesPage = new QWidget;
    auto* examplesLayout = new QVBoxLayout(examplesPage);
    examplesLayout->setContentsMargins(6, 6, 6, 6);
    examplesLayout->setSpacing(4);
    m_exampleSearch = new QLineEdit;
    m_exampleSearch->setPlaceholderText(QStringLiteral("搜索示例…"));
    examplesLayout->addWidget(m_exampleSearch);
    m_exampleList = new QListWidget;
    examplesLayout->addWidget(m_exampleList, 1);
    m_exampleInfo = new QLabel(QStringLiteral("从示例库选择一个程序"));
    m_exampleInfo->setWordWrap(true);
    m_exampleInfo->setMaximumHeight(110);
    examplesLayout->addWidget(m_exampleInfo);
    m_sideTabs->addTab(examplesPage, QStringLiteral("示例"));

    // Outline page
    auto* outlinePage = new QWidget;
    auto* outlineLayout = new QVBoxLayout(outlinePage);
    outlineLayout->setContentsMargins(6, 6, 6, 6);
    outlineLayout->addWidget(new QLabel(QStringLiteral("模块 / 函数")));
    m_outlineList = new QListWidget;
    outlineLayout->addWidget(m_outlineList, 1);
    m_sideTabs->addTab(outlinePage, QStringLiteral("大纲"));

    // Editor tabs
    auto* editorPage = new QWidget;
    auto* editorLayout = new QVBoxLayout(editorPage);
    editorLayout->setContentsMargins(0, 0, 0, 0);
    m_editorTabs = new QTabWidget;
    m_editorTabs->setTabsClosable(true);
    m_editorTabs->setMovable(true);
    editorLayout->addWidget(m_editorTabs);

    horizontal->addWidget(m_sideTabs);
    horizontal->addWidget(editorPage);
    horizontal->setStretchFactor(0, 0);
    horizontal->setStretchFactor(1, 1);
    horizontal->setSizes({ 250, 1000 });

    m_bottomTabs = new QTabWidget(vertical);
    vertical->addWidget(m_bottomTabs);
    vertical->setStretchFactor(0, 4);
    vertical->setStretchFactor(1, 1);
    vertical->setSizes({ 560, 220 });

    // Output page
    auto* outPage = new QWidget;
    auto* outLayout = new QVBoxLayout(outPage);
    outLayout->setContentsMargins(4, 4, 4, 4);
    outLayout->setSpacing(3);
    m_runMeta = new QLabel(QStringLiteral("尚未运行程序。按 F5 编译并运行。"));
    outLayout->addWidget(m_runMeta);
    m_outputView = makeLog(outPage);
    outLayout->addWidget(m_outputView, 1);
    auto* stdinRow = new QWidget;
    auto* stdinLayout = new QHBoxLayout(stdinRow);
    stdinLayout->setContentsMargins(0, 0, 0, 0);
    stdinLayout->addWidget(new QLabel(QStringLiteral("标准输入 stdin")));
    m_stdinEdit = new QLineEdit;
    m_stdinEdit->setPlaceholderText(QStringLiteral("运行程序时传入，例如 41；留空则不传"));
    stdinLayout->addWidget(m_stdinEdit, 1);
    outLayout->addWidget(stdinRow);
    m_bottomTabs->addTab(outPage, QStringLiteral("程序输出"));

    // Build log page
    auto* buildPage = new QWidget;
    auto* buildLayout = new QVBoxLayout(buildPage);
    buildLayout->setContentsMargins(4, 4, 4, 4);
    m_commandLabel = new QLabel(QStringLiteral("尚未编译。"));
    buildLayout->addWidget(m_commandLabel);
    m_buildLog = makeLog(buildPage);
    buildLayout->addWidget(m_buildLog, 1);
    m_bottomTabs->addTab(buildPage, QStringLiteral("编译日志"));

    // Problems page
    m_problemList = new QListWidget;
    m_bottomTabs->addTab(m_problemList, QStringLiteral("问题"));

    // Normalized source page
    auto* normPage = new QWidget;
    auto* normLayout = new QVBoxLayout(normPage);
    normLayout->setContentsMargins(4, 4, 4, 4);
    auto* normNote = new QLabel(QStringLiteral("-emit-norm：方言改写后的 wei27 源码（中文/文言会生成）"));
    normLayout->addWidget(normNote);
    m_normView = makeLog(normPage);
    normLayout->addWidget(m_normView, 1);
    m_bottomTabs->addTab(normPage, QStringLiteral("规范化源码"));

    // Error code manual
    auto* codesSplitter = new QSplitter(Qt::Horizontal);
    m_codeList = new QListWidget;
    m_codeList->setMinimumWidth(190);
    m_codeList->setMaximumWidth(320);
    codesSplitter->addWidget(m_codeList);
    m_explainView = makeLog(codesSplitter);
    m_explainView->setLineWrapMode(QTextEdit::WidgetWidth);
    codesSplitter->addWidget(m_explainView);
    codesSplitter->setSizes({ 220, 700 });
    m_bottomTabs->addTab(codesSplitter, QStringLiteral("错误码手册"));

    // Pipeline page
    m_pipelineView = makeLog(m_bottomTabs);
    m_pipelineView->setLineWrapMode(QTextEdit::WidgetWidth);
    m_pipelineView->setPlainText(m_compiler->pipeline());
    m_bottomTabs->addTab(m_pipelineView, QStringLiteral("编译流程"));

    // Help page
    m_helpView = new QTextEdit;
    m_helpView->setReadOnly(true);
    m_helpView->setHtml(QString::fromUtf8(kHelpHtml));
    m_bottomTabs->addTab(m_helpView, QStringLiteral("帮助"));

    for (const CodeEntry& c : m_compiler->codes()) {
        auto* item = new QListWidgetItem(c.code + QStringLiteral("  ") + c.zh);
        item->setData(Qt::UserRole, c.code);
        m_codeList->addItem(item);
    }

    m_statusLabel = new QLabel;
    m_posLabel = new QLabel(QStringLiteral("行 1, 列 1"));
    statusBar()->addWidget(m_statusLabel);
    statusBar()->addPermanentWidget(new QLabel(QStringLiteral("UTF-8")));
    statusBar()->addPermanentWidget(m_posLabel);

    connect(m_editorTabs, &QTabWidget::currentChanged, this, &MainWindow::onTabChanged);
    connect(m_editorTabs, &QTabWidget::tabCloseRequested, this, &MainWindow::onTabClose);
    connect(m_exampleList, &QListWidget::itemDoubleClicked, this, &MainWindow::onExampleActivated);
    connect(m_fileList, &QListWidget::itemDoubleClicked, this, &MainWindow::onFileActivated);
    connect(m_outlineList, &QListWidget::itemDoubleClicked, this, &MainWindow::onOutlineActivated);
    connect(m_problemList, &QListWidget::itemDoubleClicked, this, &MainWindow::onProblemActivated);
    connect(m_codeList, &QListWidget::itemClicked, this, &MainWindow::onCodeActivated);
    connect(m_exampleSearch, &QLineEdit::textChanged, this, &MainWindow::onExampleSearch);
    connect(m_compiler, &Compiler::buildFinished, this, &MainWindow::onBuildFinished);
}

void MainWindow::createActions() {
    auto* aNew = new QAction(QStringLiteral("＋ 新建"), this);
    aNew->setShortcut(QKeySequence::New);
    connect(aNew, &QAction::triggered, this, &MainWindow::newFile);

    auto* aOpen = new QAction(QStringLiteral("打开"), this);
    aOpen->setShortcut(QKeySequence::Open);
    connect(aOpen, &QAction::triggered, this, &MainWindow::openFile);

    auto* aSave = new QAction(QStringLiteral("保存"), this);
    aSave->setShortcut(QKeySequence::Save);
    connect(aSave, &QAction::triggered, this, &MainWindow::saveFile);

    auto* aRun = new QAction(QStringLiteral("▶ 编译并运行"), this);
    aRun->setShortcut(QKeySequence(Qt::Key_F5));
    connect(aRun, &QAction::triggered, this, &MainWindow::buildRun);

    auto* aBuild = new QAction(QStringLiteral("编译"), this);
    aBuild->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));
    connect(aBuild, &QAction::triggered, this, &MainWindow::buildOnly);

    auto* aRunOnly = new QAction(QStringLiteral("运行"), this);
    aRunOnly->setShortcut(QKeySequence(QStringLiteral("Ctrl+F5")));
    connect(aRunOnly, &QAction::triggered, this, &MainWindow::runOnly);

    auto* aVerify = new QAction(QStringLiteral("校验示例"), this);
    aVerify->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+V")));
    connect(aVerify, &QAction::triggered, this, &MainWindow::verify);

    auto* aOptions = new QAction(QStringLiteral("⚙ 编译选项"), this);
    connect(aOptions, &QAction::triggered, this, &MainWindow::onOptions);

    m_themeAction = new QAction(QStringLiteral("◐ 切换主题"), this);
    connect(m_themeAction, &QAction::triggered, this, &MainWindow::toggleTheme);

    auto* aHelp = new QAction(QStringLiteral("帮助"), this);
    connect(aHelp, &QAction::triggered, this, &MainWindow::showHelp);

    auto* aAbout = new QAction(QStringLiteral("关于"), this);
    connect(aAbout, &QAction::triggered, this, &MainWindow::about);

    auto* aExit = new QAction(QStringLiteral("退出"), this);
    connect(aExit, &QAction::triggered, this, &QWidget::close);

    auto* fileMenu = menuBar()->addMenu(QStringLiteral("文件(&F)"));
    fileMenu->addAction(aNew); fileMenu->addAction(aOpen); fileMenu->addAction(aSave);
    fileMenu->addSeparator(); fileMenu->addAction(aExit);
    auto* buildMenu = menuBar()->addMenu(QStringLiteral("构建(&B)"));
    buildMenu->addAction(aRun); buildMenu->addAction(aBuild); buildMenu->addAction(aRunOnly);
    buildMenu->addAction(aVerify); buildMenu->addSeparator(); buildMenu->addAction(aOptions);
    auto* viewMenu = menuBar()->addMenu(QStringLiteral("视图(&V)"));
    viewMenu->addAction(m_themeAction);
    auto* helpMenu = menuBar()->addMenu(QStringLiteral("帮助(&H)"));
    helpMenu->addAction(aHelp); helpMenu->addAction(aAbout);

    auto* toolbar = addToolBar(QStringLiteral("主工具栏"));
    toolbar->setMovable(false);
    m_dialectBox = new QComboBox;
    m_dialectBox->addItems({ QStringLiteral("Wei 27"), QStringLiteral("中文"), QStringLiteral("文言") });
    toolbar->addWidget(new QLabel(QStringLiteral("方言 ")));
    toolbar->addWidget(m_dialectBox);
    toolbar->addSeparator();
    toolbar->addAction(aNew); toolbar->addAction(aOpen); toolbar->addAction(aSave);
    toolbar->addSeparator();
    toolbar->addAction(aRun); toolbar->addAction(aBuild); toolbar->addAction(aRunOnly);
    toolbar->addAction(aVerify);
    toolbar->addSeparator();
    toolbar->addAction(aOptions); toolbar->addAction(m_themeAction);
    connect(m_dialectBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onDialectChanged);
}

/* ---------------- theme / settings ---------------- */

void MainWindow::applyTheme() {
    const QString light = QString::fromUtf8(R"CSS(
QWidget { background: #f2f4f9; color: #1c2333; }
QToolBar, QMenuBar { background: #ffffff; border-bottom: 1px solid #e3e7f0; spacing: 4px; }
QToolBar::separator { background: #e3e7f0; width: 1px; margin: 4px 6px; }
QToolButton { padding: 4px 9px; border: 1px solid #e3e7f0; border-radius: 6px; background: #ffffff; }
QToolButton:hover { border-color: #5b57d6; color: #5b57d6; }
QTabWidget::pane { border: 1px solid #e3e7f0; background: #ffffff; }
QTabBar::tab { background: #f8f9fd; border: 1px solid #e3e7f0; padding: 5px 12px; }
QTabBar::tab:selected { background: #ffffff; border-bottom: 2px solid #5b57d6; color: #5b57d6; }
QListWidget, QTextEdit, QLineEdit, QComboBox, QPlainTextEdit { background: #ffffff; border: 1px solid #e3e7f0; }
QListWidget::item:selected, QListView::item:selected { background: #eeecff; color: #5b57d6; }
QStatusBar { background: #f8f9fd; border-top: 1px solid #e3e7f0; }
QLabel { background: transparent; }
QSplitter::handle { background: #e3e7f0; }
)CSS");
    const QString dark = QString::fromUtf8(R"CSS(
QWidget { background: #141821; color: #e4e9f4; }
QToolBar, QMenuBar { background: #1b202b; border-bottom: 1px solid #2c3444; spacing: 4px; }
QToolBar::separator { background: #2c3444; width: 1px; margin: 4px 6px; }
QToolButton { padding: 4px 9px; border: 1px solid #2c3444; border-radius: 6px; background: #202633; }
QToolButton:hover { border-color: #8b85ff; color: #8b85ff; }
QTabWidget::pane { border: 1px solid #2c3444; background: #171c26; }
QTabBar::tab { background: #202633; border: 1px solid #2c3444; padding: 5px 12px; }
QTabBar::tab:selected { background: #171c26; border-bottom: 2px solid #8b85ff; color: #8b85ff; }
QListWidget, QTextEdit, QLineEdit, QComboBox, QPlainTextEdit { background: #171c26; border: 1px solid #2c3444; color: #e4e9f4; }
QListWidget::item:selected, QListView::item:selected { background: #2e2b52; color: #b39aff; }
QStatusBar { background: #1b202b; border-top: 1px solid #2c3444; }
QLabel { background: transparent; }
QSplitter::handle { background: #2c3444; }
)CSS");
    qApp->setStyleSheet(m_dark ? dark : light);
    for (auto it = m_tabs.constBegin(); it != m_tabs.constEnd(); ++it) {
        auto* e = qobject_cast<CodeEditor*>(it.key());
        if (!e) continue;
        QPalette pal = e->palette();
        pal.setColor(QPalette::Base, QColor(m_dark ? "#171c26" : "#ffffff"));
        pal.setColor(QPalette::Text, QColor(m_dark ? "#e4e9f4" : "#1c2333"));
        e->setPalette(pal);
        e->setDark(m_dark);
    }
}

void MainWindow::loadSettings() {
    QSettings settings(QStringLiteral("WeiFoundation"), QStringLiteral("WeiStudio"));
    m_dark = settings.value(QStringLiteral("dark"), false).toBool();
    m_target = settings.value(QStringLiteral("target"), QStringLiteral("win64")).toString();
    m_checkFlag = settings.value(QStringLiteral("check"), QString()).toString();
    m_flags = settings.value(QStringLiteral("flags"), QStringList{ QStringLiteral("--verbose") }).toStringList();
    m_fontSize = settings.value(QStringLiteral("fontSize"), 12).toInt();
    const QByteArray geo = settings.value(QStringLiteral("geometry")).toByteArray();
    if (!geo.isEmpty()) restoreGeometry(geo);
}

void MainWindow::saveSettings() {
    QSettings settings(QStringLiteral("WeiFoundation"), QStringLiteral("WeiStudio"));
    settings.setValue(QStringLiteral("dark"), m_dark);
    settings.setValue(QStringLiteral("target"), m_target);
    settings.setValue(QStringLiteral("check"), m_checkFlag);
    settings.setValue(QStringLiteral("flags"), m_flags);
    settings.setValue(QStringLiteral("fontSize"), m_fontSize);
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
}

void MainWindow::toggleTheme() {
    m_dark = !m_dark;
    applyTheme();
    saveSettings();
    setStatus(m_dark ? QStringLiteral("已切换深色主题") : QStringLiteral("已切换浅色主题"));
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
        {
            QSignalBlocker blocker(m_dialectBox);
            m_dialectBox->setCurrentIndex(static_cast<int>(dialect));
        }
        refreshOutline();
        return;
    }

    auto* e = new CodeEditor(this);
    e->setPlainText(content);
    e->setFontSize(m_fontSize);
    e->setDialect(dialect);
    e->setDark(m_dark);
    QPalette pal = e->palette();
    pal.setColor(QPalette::Base, QColor(m_dark ? "#171c26" : "#ffffff"));
    pal.setColor(QPalette::Text, QColor(m_dark ? "#e4e9f4" : "#1c2333"));
    e->setPalette(pal);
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
    m_editorTabs->setCurrentIndex(index);

    {
        QSignalBlocker blocker(m_dialectBox);
        m_dialectBox->setCurrentIndex(static_cast<int>(dialect));
    }
    connect(e, &CodeEditor::cursorChanged, this, &MainWindow::onCursorChanged);
    connect(e, &CodeEditor::saveRequested, this, &MainWindow::saveFile);
    connect(e->document(), &QTextDocument::modificationChanged, this,
            [this, e](bool modified) {
                if (!m_tabs.contains(e)) return;
                m_tabs[e].dirty = modified;
                const int i = m_editorTabs->indexOf(e);
                if (i >= 0)
                    m_editorTabs->setTabText(i, m_tabs[e].name + (modified ? QStringLiteral(" *") : QString()));
            });
    refreshOutline();
}

void MainWindow::onTabChanged(int index) {
    auto* e = qobject_cast<CodeEditor*>(m_editorTabs->widget(index));
    if (!e) return;
    {
        QSignalBlocker blocker(m_dialectBox);
        m_dialectBox->setCurrentIndex(static_cast<int>(e->dialect()));
    }
    if (m_tabs.contains(e)) {
        const TabData& data = m_tabs.value(e);
        if (data.hasExpected) {
            m_exampleInfo->setText(QStringLiteral("%1\n方言 %2 · 预期退出码 %3\n预期输出：%4")
                .arg(data.name).arg(QString::fromUtf8(wei::dialectKey(data.dialect)))
                .arg(data.expectedExit).arg(data.expected));
        }
    }
    e->setDiagnostics(m_lastBuiltFile == (m_tabs.contains(e) ? m_tabs.value(e).name : QString())
                          ? m_lastDiagnostics : QVector<wei::Diagnostic>());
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
    setStatus(QStringLiteral("方言：") + QString::fromUtf8(wei::dialectName(dialect)));
}

void MainWindow::onCursorChanged(int line, int col) {
    m_posLabel->setText(QStringLiteral("行 %1, 列 %2").arg(line).arg(col));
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
    for (const QString& name : m_compiler->workspaceFiles()) {
        auto* item = new QListWidgetItem(QStringLiteral("◆  ") + name);
        item->setData(Qt::UserRole, name);
        m_fileList->addItem(item);
    }
    if (m_fileList->count() == 0)
        new QListWidgetItem(QStringLiteral("（工作区为空，按 Ctrl+S 保存）"), m_fileList);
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
        header->setBackground(QColor(m_dark ? "#262d3c" : "#eef1f8"));
        m_exampleList->addItem(header);
        for (const ExampleEntry& e : matches) {
            auto* item = new QListWidgetItem((e.hasExpected ? QStringLiteral("✓  ") : QStringLiteral("◇  ")) + e.file);
            item->setData(Qt::UserRole, e.file);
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
        auto* item = new QListWidgetItem(
            (symbol.kind == "part" ? QStringLiteral("▣  ") : QStringLiteral("ƒ  "))
            + fromCore(symbol.name) + QStringLiteral("   :") + QString::number(symbol.line));
        item->setData(Qt::UserRole, symbol.line);
        m_outlineList->addItem(item);
    }
    if (m_outlineList->count() == 0)
        new QListWidgetItem(QStringLiteral("（未发现 create.mod / part 声明）"), m_outlineList);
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
    else m_bottomTabs->setCurrentIndex(1);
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
        m_bottomTabs->setCurrentIndex(6);
        return;
    }
    m_busy = true;
    setStatus(mode == 2 ? QStringLiteral("运行中…") : QStringLiteral("编译中…"));
    m_compiler->build(makeRequest(mode));
}

void MainWindow::buildRun() { doBuild(1); }
void MainWindow::buildOnly() { doBuild(0); }
void MainWindow::runOnly() { doBuild(2); }
void MainWindow::verify() { doBuild(3); }

void MainWindow::onBuildFinished() {
    m_busy = false;
    showResult(m_compiler->lastResult());
}

void MainWindow::setStatus(const QString& text, bool bad) {
    m_statusLabel->setText(QStringLiteral("●  ") + text);
    m_statusLabel->setStyleSheet(QStringLiteral("color:") + (bad ? QStringLiteral("#d33d4c") : QStringLiteral("#12805a")));
    statusBar()->showMessage(text, 4000);
}

void MainWindow::refreshProblems(const BuildResult& result) {
    m_problemList->clear();
    m_lastDiagnostics = result.diagnostics;
    if (result.diagnostics.isEmpty()) {
        new QListWidgetItem(QStringLiteral("✓  没有诊断信息"), m_problemList);
        return;
    }
    for (int i = 0; i < result.diagnostics.size(); ++i) {
        const wei::Diagnostic& d = result.diagnostics.at(i);
        QString location;
        if (!d.file.empty()) location += QFileInfo(fromCore(d.file)).fileName();
        if (d.line > 0) location += QStringLiteral(":%1:%2").arg(d.line).arg(d.col);
        QString text = (d.severity == "warning" ? QStringLiteral("⚠  ") : QStringLiteral("✖  "))
            + fromCore(d.message);
        if (!d.code.empty()) text += QStringLiteral("   [") + fromCore(d.code) + QStringLiteral("]");
        if (!location.isEmpty()) text += QStringLiteral("\n    ") + location;
        if (!d.help.empty()) text += QStringLiteral("\n    help: ") + fromCore(d.help.front());
        if (!d.stage.empty()) text += QStringLiteral("\n    阶段: ") + fromCore(d.stage);
        auto* item = new QListWidgetItem(text);
        item->setData(Qt::UserRole, i);
        m_problemList->addItem(item);
    }
}

void MainWindow::showResult(const BuildResult& result) {
    m_commandLabel->setText(result.command.isEmpty() ? QStringLiteral("（仅运行，跳过编译）") : result.command);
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
    if (!result.ok && !result.diagnostics.isEmpty()) m_bottomTabs->setCurrentIndex(2);
    else if (result.hasRun) m_bottomTabs->setCurrentIndex(0);
    else m_bottomTabs->setCurrentIndex(1);

    QString status = result.ok ? QStringLiteral("构建成功") : QStringLiteral("构建失败");
    if (result.hasRun && result.matchChecked && result.match) status = QStringLiteral("示例校验通过");
    if (result.hasRun && result.matchChecked && !result.match) status = QStringLiteral("校验未通过");
    if (result.command.isEmpty() && result.ok) status = QStringLiteral("运行完成");
    setStatus(status, failed);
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
    for (int size = 10; size <= 18; ++size) fontBox->addItem(QString::number(size) + QStringLiteral(" pt"));
    fontBox->setCurrentIndex(qBound(0, m_fontSize - 10, fontBox->count() - 1));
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
    auto* mtgInfo = new QLabel(m_compiler->mtgPath());
    mtgInfo->setWordWrap(true);
    mtgInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(QStringLiteral("编译器"), mtgInfo);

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
    m_fontSize = fontBox->currentIndex() + 10;
    for (auto it = m_tabs.constBegin(); it != m_tabs.constEnd(); ++it)
        if (auto* e = qobject_cast<CodeEditor*>(it.key())) e->setFontSize(m_fontSize);
    saveSettings();
    setStatus(QStringLiteral("编译选项已更新"));
}

void MainWindow::showHelp() { m_bottomTabs->setCurrentIndex(6); }

void MainWindow::about() {
    QMessageBox::about(this, QStringLiteral("关于 Wei Studio"),
        QStringLiteral("<h3>Wei Studio</h3><p>Qt 6 Widgets 版本的维语言 IDE。</p>"
                       "<p>编译器：%1</p><p>工作区：%2</p>"
                       "<p>核心词法 / 诊断逻辑为纯 C++17，界面使用 Qt Widgets；"
                       "源码与生成物均在本机。</p>")
        .arg(m_compiler->mtgPath(), m_compiler->workspace()));
}
