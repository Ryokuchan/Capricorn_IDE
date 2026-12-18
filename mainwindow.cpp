#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QAction>
#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QCompleter>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QStyle>
#include <functional>
#include <QFileSystemModel>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStringListModel>
#include <QStatusBar>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QToolBar>
#include <QVBoxLayout>
#include <QDockWidget>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QPainter>
#include <QDirIterator>
#include <QDesktopServices>
#include <QUrl>
#include <QSettings>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTimer>
#include <QWidgetAction>
#include <QStyle>
#include <functional>

CodeEditor::CodeEditor(QWidget *parent) : QPlainTextEdit(parent) {}
void CodeEditor::setCompleter(QCompleter *completer) {
    if (m_completer) disconnect(m_completer, nullptr, this, nullptr);
    m_completer = completer;
    if (m_completer) {
        m_completer->setWidget(this);
        m_completer->setCompletionMode(QCompleter::PopupCompletion);
        m_completer->setCaseSensitivity(Qt::CaseInsensitive);
        connect(m_completer, QOverload<const QString &>::of(&QCompleter::activated), this, [this](const QString &completion) {
            QTextCursor cursor = textCursor();
            const int extra = completion.size() - m_completer->completionPrefix().size();
            cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, m_completer->completionPrefix().size());
            cursor.insertText(completion.right(extra));
            setTextCursor(cursor);
        });
    }
}
void CodeEditor::keyPressEvent(QKeyEvent *event) {
    if (m_completer && m_completer->popup()->isVisible() &&
        (event->key() == Qt::Key_Enter || event->key() == Qt::Key_Return || event->key() == Qt::Key_Escape || event->key() == Qt::Key_Tab)) {
        event->ignore(); return;
    }
    QPlainTextEdit::keyPressEvent(event);
    if (!m_completer || event->modifiers().testFlag(Qt::ControlModifier) || event->text().isEmpty()) return;
    const QString prefix = textCursor().block().text().mid(0, textCursor().positionInBlock()).split(QRegularExpression("\\W")).last();
    if (prefix.size() < 2) { m_completer->popup()->hide(); return; }
    m_completer->setCompletionPrefix(prefix);
    QRect rect = cursorRect();
    rect.setWidth(m_completer->popup()->sizeHintForColumn(0) + m_completer->popup()->verticalScrollBar()->sizeHint().width());
    m_completer->complete(rect);
}
void CodeEditor::paintEvent(QPaintEvent *event) {
    QPlainTextEdit::paintEvent(event);
    QPainter painter(viewport());
    QTextBlock block=firstVisibleBlock();
    while(block.isValid()){
        const int line=block.blockNumber()+1;
        const QRectF rect=blockBoundingGeometry(block).translated(contentOffset());
        if(rect.top()>viewport()->height()) break;
        if(rect.bottom()>=0&&m_gitChangedLines.contains(line)) painter.fillRect(QRect(0,int(rect.top()),4,int(rect.height())),QColor("#56d68b"));
        block=block.next();
    }
}

CppHighlighter::CppHighlighter(QTextDocument *parent) : QSyntaxHighlighter(parent) {
    auto addRule = [this](const QString &pattern, const QColor &color, bool bold = false) {
        Rule rule; rule.pattern = QRegularExpression(pattern); rule.format.setForeground(color);
        if (bold) rule.format.setFontWeight(QFont::Bold);
        rules.append(rule);
    };
    addRule("\\b(auto|bool|break|case|char|class|const|continue|double|else|enum|false|for|if|int|long|namespace|new|nullptr|private|protected|public|return|short|signed|sizeof|static|std|string|struct|switch|this|true|try|void|while|using|include)\\b", QColor("#c792ea"), true);
    addRule("\\b(0[xX][0-9a-fA-F]+|[0-9]+)\\b", QColor("#f78c6c"));
    addRule("\"[^\"\\\\]*(\\\\.[^\"\\\\]*)*\"", QColor("#c3e88d"));
    addRule("\\b[A-Z_][A-Z0-9_]*\\b", QColor("#ffcb6b"));
    commentFormat.setForeground(QColor("#697098"));
}
void CppHighlighter::highlightBlock(const QString &text) {
    for (const Rule &rule : rules) {
        auto matches = rule.pattern.globalMatch(text);
        while (matches.hasNext()) { auto match = matches.next(); setFormat(match.capturedStart(), match.capturedLength(), rule.format); }
    }
    const int commentStart = text.indexOf("//");
    if (commentStart >= 0) setFormat(commentStart, text.size() - commentStart, commentFormat);
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow), editor(new CodeEditor(this)),
      output(new QPlainTextEdit(this)), consoleInput(new QLineEdit(this)), consoleOutput(new QPlainTextEdit(this)), consoleProcess(new QProcess(this)), completer(new QCompleter(this)), highlighter(nullptr),
      process(new QProcess(this)), debugger(new QProcess(this)), gitProcess(new QProcess(this)),
      fileTree(new QTreeWidget(this)), createPanel(new QWidget(this)),
      createType(new QComboBox(createPanel)), createName(new QLineEdit(createPanel)),
      tabs(new QTabWidget(this)),
      debugPopup(new QWidget(this)), continueButton(new QToolButton(debugPopup)),
      stopButton(new QToolButton(debugPopup)), debugStateLabel(new QLabel("Не активна", debugPopup)) {
    ui->setupUi(this);
    setWindowTitle("Capricorn — C++ IDE"); resize(1200, 780);
    setStyleSheet(R"(
        QMainWindow, QWidget { background:#171923; color:#d8dee9; }
        QMenuBar, QToolBar, QDockWidget::title { background:#202330; color:#d8dee9; }
        QMenuBar { padding:5px; } QMenuBar::item:selected, QMenu::item:selected { background:#34394b; }
        QMenu { background:#202330; color:#d8dee9; border:1px solid #34394b; }
        QToolBar { border:0; spacing:8px; padding:6px 10px; }
        QToolBar QToolButton { color:#d8dee9; padding:7px 12px; border:1px solid transparent; border-radius:6px; }
        QToolBar QToolButton:hover { background:#34394b; border-color:#454b60; }
        QToolBar QToolButton:pressed { background:#252a3a; }
        QToolButton { color:#d8dee9; padding:6px 10px; border-radius:5px; }
        QToolButton:hover { background:#34394b; }
        QMenuBar::item { padding:7px 12px; border-radius:5px; }
        QDockWidget::title { padding:7px; }
        QTreeWidget { background:#1d202b; border:0; padding:5px; }
        QTreeWidget::item { padding:4px; } QTreeWidget::item:selected { background:#34394b; }
        QDockWidget { min-width:0; }
        QDockWidget::close-button, QDockWidget::float-button { width:20px; height:20px; border:0; border-radius:4px; background:#303547; }
        QDockWidget::close-button:hover, QDockWidget::float-button:hover { background:#4f7cff; }
        QStatusBar { background:#202330; color:#aab2c5; }
        QTabWidget::pane { border:0; }
        QTabBar::tab { background:#202330; color:#aab2c5; padding:8px 14px; margin-right:2px; }
        QTabBar::tab:selected { background:#303547; color:#fff; border-top:2px solid #4f7cff; }
        QTabBar::tab:hover { background:#34394b; }
    )");

    auto *centralLayout = new QVBoxLayout(ui->centralwidget);
    centralLayout->setContentsMargins(0,0,0,0); centralLayout->setSpacing(0);
    tabs->setTabsClosable(true); tabs->setDocumentMode(true); tabs->setMovable(true);
    tabs->setMinimumSize(0,0);
    ui->centralwidget->setMinimumSize(0,0);
    centralLayout->addWidget(tabs,1);
    editor->setMinimumSize(0,0);
    tabs->setStyleSheet("QTabWidget::pane { border:0; } QTabWidget > QWidget { min-width:0; min-height:0; }");
    editor->setStyleSheet("QPlainTextEdit { background:#171923; color:#d8dee9; selection-background-color:#3b4252; font-family:monospace; font-size:12pt; padding:10px; border:1px solid #252a3a; border-radius:4px; } QScrollBar:vertical { width:12px; background:#202330; } QScrollBar::handle:vertical { background:#4a5064; min-height:24px; border-radius:5px; } QScrollBar::horizontal { height:12px; background:#202330; }");
    highlighter = new CppHighlighter(editor->document());

    fileTree->setHeaderHidden(true);
    fileTree->setRootIsDecorated(true);
    fileTree->setIndentation(18);
    auto *projectDock = new QDockWidget("ПРОЕКТ", this); projectDock->setObjectName("projectExplorerDock"); projectDock->setMinimumWidth(0); projectDock->setMinimumSize(0,0);
    auto *projectTitleBar = new QWidget(projectDock);
    auto *projectTitleLayout = new QHBoxLayout(projectTitleBar); projectTitleLayout->setContentsMargins(8,3,4,3); projectTitleLayout->setSpacing(4);
    auto *projectTitle = new QLabel("ПРОЕКТ", projectTitleBar); projectTitle->setStyleSheet("font-weight:bold; color:#d8dee9;");
    auto *projectFloatButton = new QToolButton(projectTitleBar); projectFloatButton->setText("↗"); projectFloatButton->setToolTip("Открепить панель"); projectFloatButton->setFixedSize(24,24);
    auto *projectCloseButton = new QToolButton(projectTitleBar); projectCloseButton->setText("×"); projectCloseButton->setToolTip("Скрыть панель"); projectCloseButton->setFixedSize(24,24);
    const QString dockButtonStyle = "QToolButton { color:#aab2c5; background:#303547; border:0; border-radius:4px; font-size:16px; padding:0; } QToolButton:hover { color:white; background:#4f7cff; }";
    projectFloatButton->setStyleSheet(dockButtonStyle); projectCloseButton->setStyleSheet(dockButtonStyle);
    projectTitleLayout->addWidget(projectTitle); projectTitleLayout->addStretch(); projectTitleLayout->addWidget(projectFloatButton); projectTitleLayout->addWidget(projectCloseButton);
    projectDock->setTitleBarWidget(projectTitleBar);
    connect(projectCloseButton,&QToolButton::clicked,projectDock,&QDockWidget::hide);
    connect(projectFloatButton,&QToolButton::clicked,this,[this,projectDock]{ projectDock->setFloating(!projectDock->isFloating()); });
    auto *projectPanel = new QWidget(projectDock); auto *projectLayout = new QVBoxLayout(projectPanel); projectLayout->setContentsMargins(5,6,5,5); projectLayout->setSpacing(5);
    auto *projectToolbar = new QHBoxLayout;
    auto *folderButton = new QPushButton("Открыть", projectPanel);
    auto *plusButton = new QToolButton(projectPanel); plusButton->setText("+"); plusButton->setToolTip("Создать файл или папку"); plusButton->setFixedSize(30,30);
    projectToolbar->addStretch(); projectToolbar->addWidget(plusButton);
    projectLayout->addLayout(projectToolbar);
    createPanel->setVisible(false);
    auto *createLayout = new QVBoxLayout(createPanel); createLayout->setContentsMargins(4,4,4,4); createLayout->setSpacing(4);
    createType->addItems({"Файл C++ (.cpp)", "Заголовок C++ (.h)", "Заголовок C++ (.hpp)", "Файл C (.c)", "Заголовок C (.h)", "README (.md)", "Текст (.txt)", "Папка"});
    createName->setPlaceholderText("Имя нового объекта");
    auto *createButton = new QPushButton("Создать", createPanel);
    auto *cancelCreateButton = new QPushButton("Отмена", createPanel);
    auto *createButtons = new QHBoxLayout; createButtons->addWidget(createButton); createButtons->addWidget(cancelCreateButton);
    createLayout->addWidget(createType); createLayout->addWidget(createName); createLayout->addLayout(createButtons);
    createPanel->setStyleSheet("QWidget { background:#252a3a; border-radius:5px; } QLineEdit, QComboBox { background:#171923; color:#d8dee9; border:1px solid #4f7cff; padding:5px; }");
    projectLayout->addWidget(createPanel); projectLayout->addWidget(fileTree);
    projectDock->setWidget(projectPanel); addDockWidget(Qt::LeftDockWidgetArea,projectDock);
    connect(folderButton,&QPushButton::clicked,this,&MainWindow::chooseProjectFolder);
    connect(plusButton,&QToolButton::clicked,this,&MainWindow::toggleCreatePanel);
    connect(createButton,&QPushButton::clicked,this,&MainWindow::createFromPanel);
    connect(cancelCreateButton,&QPushButton::clicked,createPanel,&QWidget::hide);
    connect(fileTree,&QTreeWidget::itemDoubleClicked,this,&MainWindow::openTreeFile);
    connect(tabs,&QTabWidget::currentChanged,this,&MainWindow::switchTab);
    connect(tabs,&QTabWidget::tabCloseRequested,this,&MainWindow::closeTab);
    connect(editor,&QPlainTextEdit::textChanged,this,[this]{
        if (!currentFile.isEmpty() && editors.contains(currentFile)) { modifiedFiles.insert(currentFile); updateTab(tabs->currentIndex()); }
    });

    QStringList words={"alignas","auto","bool","break","case","catch","char","class","const","constexpr","continue","cout","cin","decltype","default","delete","do","double","else","enum","false","float","for","if","include","int","long","main","namespace","new","nullptr","private","public","return","sizeof","std","string","struct","switch","template","this","true","try","using","void","while","vector","printf","scanf","endl"};
    completer->setModel(new QStringListModel(words,completer)); editor->setCompleter(completer);
    output->setReadOnly(true); output->setStyleSheet("QPlainTextEdit { background:#101116; color:#c3e88d; font-family:monospace; border:0; padding:6px; }");
    consoleInput->setPlaceholderText("Введите команду…");
    consoleInput->setStyleSheet("QLineEdit { background:#101116; color:#c3e88d; font-family:monospace; border:0; border-top:1px solid #303547; padding:8px; }");
    auto *terminalTabs = new QTabWidget(this);
    terminalTabs->setDocumentMode(true);
    terminalTabs->setStyleSheet("QTabWidget::pane { border:0; } QTabBar::tab { background:#202330; color:#aab2c5; padding:7px 14px; } QTabBar::tab:selected { background:#303547; color:white; }");
    auto *outputPage = new QWidget(terminalTabs);
    auto *outputLayout = new QVBoxLayout(outputPage);
    outputLayout->setContentsMargins(0,0,0,0);
    outputLayout->addWidget(output);
    terminalTabs->addTab(outputPage, "Вывод");

    auto *consolePage = new QWidget(terminalTabs);
    auto *consoleLayout = new QVBoxLayout(consolePage);
    consoleLayout->setContentsMargins(0,0,0,0);
    consoleOutput->setParent(consolePage);
    consoleOutput->setReadOnly(true);
    consoleOutput->setStyleSheet("QPlainTextEdit { background:#101116; color:#c3e88d; font-family:monospace; border:0; padding:6px; }");
    consoleLayout->addWidget(consoleOutput);
    consoleLayout->addWidget(consoleInput);
    terminalTabs->addTab(consolePage, "Консоль");
    connect(consoleInput, &QLineEdit::returnPressed, this, &MainWindow::executeConsoleCommand);
    connect(consoleProcess, &QProcess::readyReadStandardOutput, this, [this]{ consoleOutput->moveCursor(QTextCursor::End); consoleOutput->insertPlainText(QString::fromLocal8Bit(consoleProcess->readAllStandardOutput())); consoleOutput->moveCursor(QTextCursor::End); });
    connect(consoleProcess, &QProcess::readyReadStandardError, this, [this]{ consoleOutput->moveCursor(QTextCursor::End); consoleOutput->insertPlainText(QString::fromLocal8Bit(consoleProcess->readAllStandardError())); consoleOutput->moveCursor(QTextCursor::End); });
    connect(consoleProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int code, QProcess::ExitStatus){ consoleOutput->appendPlainText(QString("\n[процесс завершён, код %1]").arg(code)); });

    auto *outputDock=new QDockWidget("ВЫВОД",this); outputDock->setObjectName("outputDock"); outputDock->setMinimumSize(0,0);
    auto *outputTitleBar = new QWidget(outputDock);
    auto *outputTitleLayout = new QHBoxLayout(outputTitleBar); outputTitleLayout->setContentsMargins(8,3,4,3); outputTitleLayout->setSpacing(4);
    auto *outputTitle = new QLabel("ВЫВОД", outputTitleBar); outputTitle->setStyleSheet("font-weight:bold; color:#d8dee9;");
    auto *outputFloatButton = new QToolButton(outputTitleBar); outputFloatButton->setText("↗"); outputFloatButton->setToolTip("Открепить панель"); outputFloatButton->setFixedSize(24,24); outputFloatButton->setStyleSheet(dockButtonStyle);
    auto *outputCloseButton = new QToolButton(outputTitleBar); outputCloseButton->setText("×"); outputCloseButton->setToolTip("Скрыть панель"); outputCloseButton->setFixedSize(24,24); outputCloseButton->setStyleSheet(dockButtonStyle);
    outputTitleLayout->addWidget(outputTitle); outputTitleLayout->addStretch(); outputTitleLayout->addWidget(outputFloatButton); outputTitleLayout->addWidget(outputCloseButton);
    outputDock->setTitleBarWidget(outputTitleBar);
    connect(outputCloseButton,&QToolButton::clicked,outputDock,&QDockWidget::hide);
    connect(outputFloatButton,&QToolButton::clicked,this,[this,outputDock]{ outputDock->setFloating(!outputDock->isFloating()); });
    outputDock->setWidget(terminalTabs); addDockWidget(Qt::BottomDockWidgetArea,outputDock); outputDock->setMinimumHeight(0);
    auto *fileMenu=menuBar()->addMenu("Файл");
    auto *newAction=fileMenu->addAction("Новый файл в проекте…"); connect(newAction,&QAction::triggered,this,&MainWindow::createProjectFile);
    auto *openAction=fileMenu->addAction("Открыть файл…"); openAction->setShortcut(QKeySequence::Open); connect(openAction,&QAction::triggered,this,&MainWindow::openFile);
    auto *folderAction=fileMenu->addAction("Открыть папку проекта…"); connect(folderAction,&QAction::triggered,this,&MainWindow::chooseProjectFolder);
    auto *buildAction=fileMenu->addAction("Собрать"); buildAction->setShortcut(Qt::Key_F7); connect(buildAction,&QAction::triggered,this,&MainWindow::build);
    auto *saveAction=fileMenu->addAction("Сохранить"); saveAction->setShortcut(QKeySequence::Save); connect(saveAction,&QAction::triggered,this,&MainWindow::saveFile);

    auto *viewMenu=menuBar()->addMenu("Вид");
    viewMenu->addAction(projectDock->toggleViewAction());
    viewMenu->addAction(outputDock->toggleViewAction());

    auto *gitMenu=menuBar()->addMenu("Git");
    auto *cloneAction=gitMenu->addAction("Клонировать репозиторий…"); connect(cloneAction,&QAction::triggered,this,&MainWindow::cloneRepository);
    gitMenu->addSeparator();
    auto *pullAction=gitMenu->addAction("Pull"); connect(pullAction,&QAction::triggered,this,&MainWindow::gitPull);
    auto *commitAction=gitMenu->addAction("Commit и Push…"); connect(commitAction,&QAction::triggered,this,&MainWindow::gitCommitPush);
    auto *statusAction=gitMenu->addAction("Обновить статус"); connect(statusAction,&QAction::triggered,this,&MainWindow::gitStatus);
    gitMenu->addSeparator();
    auto *loginAction=gitMenu->addAction("Подключить GitHub…"); gitAccountAction=loginAction; connect(loginAction,&QAction::triggered,this,&MainWindow::githubLogin);
    auto *logoutAction=gitMenu->addAction("Выйти из GitHub"); gitLogoutAction=logoutAction; logoutAction->setVisible(false); connect(logoutAction,&QAction::triggered,this,&MainWindow::githubLogout);

    auto *toolbar=addToolBar("Действия"); toolbar->setMovable(false);
    auto *runAction=toolbar->addAction("▶ Запуск"); connect(runAction,&QAction::triggered,this,&MainWindow::runProgram);
    auto *debugButton=new QToolButton(toolbar); debugButton->setText("Отладка"); debugButton->setToolButtonStyle(Qt::ToolButtonTextOnly); debugButton->setPopupMode(QToolButton::InstantPopup); debugButton->setArrowType(Qt::NoArrow);
    auto *debugMenu=new QMenu(debugButton);
    auto *startAction=debugMenu->addAction("Начать отладку"); connect(startAction,&QAction::triggered,this,&MainWindow::startDebugging);
    auto *breakAction=debugMenu->addAction("Добавить/убрать брейкпоинт"); connect(breakAction,&QAction::triggered,this,&MainWindow::addBreakpoint); debugMenu->addSeparator();
    auto *debugPanel=new QWidget(debugMenu); auto *debugLayout=new QVBoxLayout(debugPanel); debugLayout->setContentsMargins(8,6,8,6);
    continueButton->setText("Продолжить"); stopButton->setText("Остановить"); continueButton->setEnabled(false); stopButton->setEnabled(false);
    continueButton->setStyleSheet("QToolButton { background:#176b45; color:white; padding:7px 12px; border-radius:4px; } QToolButton:disabled { background:#34394b; color:#777; }");
    stopButton->setStyleSheet("QToolButton { background:#a93245; color:white; padding:7px 12px; border-radius:4px; } QToolButton:disabled { background:#34394b; color:#777; }");
    debugStateLabel->setStyleSheet("QLabel { padding:7px; color:#aab2c5; }"); debugLayout->addWidget(debugStateLabel); debugLayout->addWidget(continueButton); debugLayout->addWidget(stopButton);
    auto *debugPanelAction=new QWidgetAction(debugMenu); debugPanelAction->setDefaultWidget(debugPanel); debugMenu->addAction(debugPanelAction); debugButton->setMenu(debugMenu); toolbar->addWidget(debugButton);
    connect(continueButton,&QToolButton::clicked,this,&MainWindow::continueDebugging); connect(stopButton,&QToolButton::clicked,this,&MainWindow::stopDebugging);

    connect(process,&QProcess::readyReadStandardOutput,this,[this]{appendOutput(QString::fromLocal8Bit(process->readAllStandardOutput()));});
    connect(process,&QProcess::readyReadStandardError,this,[this]{appendOutput(QString::fromLocal8Bit(process->readAllStandardError()));});
    connect(process,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this](int code,QProcess::ExitStatus){appendOutput(QString("\n[Процесс завершён, код %1]\n").arg(code));updateDebugState("Программа завершена","#aab2c5");});
    connect(debugger,&QProcess::readyReadStandardOutput,this,&MainWindow::debuggerReady);
    connect(debugger,&QProcess::readyReadStandardError,this,&MainWindow::debuggerReady);
    connect(debugger,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,&MainWindow::debuggerFinished);
    gitProcess->setProcessChannelMode(QProcess::MergedChannels);
    connect(gitProcess,&QProcess::readyRead,this,[this]{
        const QString chunk=QString::fromLocal8Bit(gitProcess->readAll());
        appendOutput(chunk);
        if(!gitProcess->property("githubLogin").toBool()) return;
        static const QRegularExpression deviceCode("\\b[A-Z0-9]{4}-[A-Z0-9]{4}\\b");
        const auto match=deviceCode.match(chunk);
        if(match.hasMatch()){
            const QString code=match.captured(0);
            QApplication::clipboard()->setText(code);
            QMessageBox::information(this,"Вход в GitHub",QString("Одноразовый код скопирован.\n\nОткройте https://github.com/login/device и вставьте код:\n\n%1").arg(code));
        }
    });
    connect(gitProcess,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this](int code,QProcess::ExitStatus status){
        const bool login=gitProcess->property("githubLogin").toBool();
        gitProcess->setProperty("githubLogin",false);
        if(status==QProcess::NormalExit && code==0) appendOutput("\n[Git: операция выполнена]\n");
        else appendOutput(QString("\n[Git: ошибка, код %1]\n").arg(code));
        if(login&&status==QProcess::NormalExit&&code==0){
            updateGitHubMenu();
            statusBar()->showMessage("GitHub подключён через GitHub CLI");
        }
        updateGitLineMarkers();
    });
    createEditorTab(QString(),"#include <iostream>\n\nint main()\n{\n    std::cout << \"Hello, Capricorn!\" << std::endl;\n    return 0;\n}\n");
    const QSettings settings("Capricorn","Capricorn");
    projectFolder = QDir::cleanPath(settings.value("project/lastFolder").toString());
    if (!projectFolder.isEmpty() && QDir(projectFolder).exists()) {
        refreshProjectTree();
        setWindowTitle(QFileInfo(projectFolder).fileName()+" — Capricorn");
        statusBar()->showMessage("Проект восстановлен: "+projectFolder);
    } else {
        projectFolder.clear();
    }
    githubUser=QSettings("Capricorn","Capricorn").value("github/user").toString();
    const QString ghPath=githubCliPath();
    if(!ghPath.isEmpty()) {
        QProcess authCheck;
        authCheck.start(ghPath,{"auth","status","--hostname","github.com"});
        if(authCheck.waitForFinished(4000)&&authCheck.exitCode()==0) {
            QProcess setupGit;
            setupGit.start(ghPath,{"auth","setup-git"});
            setupGit.waitForFinished(5000);
            QProcess who;
            who.start(ghPath,{"api","user","--hostname","github.com","--jq",".login"});
            if(who.waitForFinished(5000)&&who.exitCode()==0)
                githubUser=QString::fromLocal8Bit(who.readAllStandardOutput()).trimmed();
            else
                githubUser.clear();
        } else {
            githubUser.clear();
        }
        QSettings("Capricorn","Capricorn").setValue("github/user",githubUser);
    } else {
        githubUser.clear();
    }
    updateGitHubMenu();
    connect(gitProcess,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){
        if(error==QProcess::FailedToStart) appendOutput("\nGit/GitHub tool could not start: "+gitProcess->errorString()+"\n");
    });
    statusBar()->showMessage("Готово · Ctrl+Space — автодополнение · выберите папку проекта слева");
}
MainWindow::~MainWindow() { delete ui; }
void MainWindow::setActiveEditor(CodeEditor *codeEditor) {
    if (!codeEditor) return;
    editor = codeEditor;
    highlighter = highlighters.value(currentFile, nullptr);
    if (!highlighter) {
        highlighter = new CppHighlighter(editor->document());
        highlighters.insert(currentFile, highlighter);
    }
    editor->setCompleter(completer);
}
void MainWindow::updateTab(int index) {
    if (index < 0) return;
    auto *tabEditor = qobject_cast<CodeEditor*>(tabs->widget(index));
    if (!tabEditor) return;
    const QString path = tabEditor->property("path").toString();
    QString name = path.isEmpty() ? "Новый файл" : QFileInfo(path).fileName();
    const bool dirty = modifiedFiles.contains(path);
    tabs->setTabText(index, dirty ? QString("• %1").arg(name) : name);
    QFont font = tabs->tabBar()->font(); font.setItalic(dirty); tabs->tabBar()->setFont(font);
}
void MainWindow::switchTab(int index) {
    if (index < 0) return;
    auto *tabEditor = qobject_cast<CodeEditor*>(tabs->widget(index));
    if (!tabEditor) return;
    currentFile = tabEditor->property("path").toString();
    setActiveEditor(tabEditor);
    updateTab(index);
    const QString projectName = projectFolder.isEmpty() ? QString() : QFileInfo(projectFolder).fileName();
    const QString titleSuffix = projectName.isEmpty() ? QString("Capricorn") : projectName + " — Capricorn";
    setWindowTitle((currentFile.isEmpty() ? QString("Новый файл") : QFileInfo(currentFile).fileName()) + " — " + titleSuffix);
}
void MainWindow::closeTab(int index) {
    auto *tabEditor=qobject_cast<CodeEditor*>(tabs->widget(index)); if(!tabEditor) return;
    const QString path=tabEditor->property("path").toString();
    if(modifiedFiles.contains(path)) {
        auto answer=QMessageBox::question(this,"Несохранённые изменения","Сохранить изменения перед закрытием?",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel);
        if(answer==QMessageBox::Cancel) return;
        if(answer==QMessageBox::Save) {
            QString savePath=path;
            if(savePath.isEmpty()) {
                savePath=QFileDialog::getSaveFileName(this,"Сохранить файл",projectFolder.isEmpty()?QDir::homePath()+"/main.cpp":QDir(projectFolder).filePath("main.cpp"),"Source files (*.cpp *.c *.h);;Markdown (*.md);;Text (*.txt)");
                if(savePath.isEmpty()) return;
            }
            if(!saveEditorToPath(tabEditor,savePath)) return;
            if(savePath!=path) {
                CppHighlighter *tabHighlighter=highlighters.take(path);
                editors.remove(path);
                tabEditor->setProperty("path",savePath);
                editors.insert(savePath,tabEditor);
                if(tabHighlighter) highlighters.insert(savePath,tabHighlighter);
                currentFile=savePath;
            }
            modifiedFiles.remove(path);
            modifiedFiles.remove(savePath);
            updateTab(index);
        }
    }
    tabs->removeTab(index);
    editors.remove(path);
    highlighters.remove(path);
    modifiedFiles.remove(path);
    tabEditor->deleteLater();
    if(tabs->count()==0) createEditorTab(QString(),QString());
}
void MainWindow::createEditorTab(const QString &path,const QString &contents) {
    if(!path.isEmpty()&&editors.contains(path)) { tabs->setCurrentWidget(editors.value(path)); return; }
    auto *code=new CodeEditor(tabs); code->setStyleSheet(editor->styleSheet()); code->setProperty("path",path);
    code->setPlainText(contents); code->document()->setModified(false);
    auto *syntax=new CppHighlighter(code->document());
    code->setCompleter(completer);
    connect(code,&QPlainTextEdit::textChanged,this,[this,code]{
        const QString p=code->property("path").toString();
        if(!p.isEmpty()||tabs->indexOf(code)>=0) { modifiedFiles.insert(p); updateTab(tabs->indexOf(code)); }
    });
    editors.insert(path,code); highlighters.insert(path,syntax);
    const int index=tabs->addTab(code,path.isEmpty()?"Новый файл":QFileInfo(path).fileName());
    tabs->setCurrentIndex(index); currentFile=path; setActiveEditor(code); updateTab(index);
}
void MainWindow::toggleCreatePanel() {
    createPanel->setVisible(!createPanel->isVisible());
    if (createPanel->isVisible()) { createName->clear(); createName->setFocus(); }
}
void MainWindow::createFromPanel() {
    if (projectFolder.isEmpty()) { chooseProjectFolder(); if (projectFolder.isEmpty()) return; }
    const QString name=createName->text().trimmed(); if (name.isEmpty()) return;
    QString target=QDir(projectFolder).filePath(name);
    if (createType->currentText()=="Папка") {
        if (!QDir().mkpath(target)) { QMessageBox::warning(this,"Ошибка","Не удалось создать папку."); return; }
    } else {
        if (QFileInfo(target).suffix().isEmpty()) {
            const QString type=createType->currentText();
            if(type.contains("Заголовок C++ (.hpp)")) target += ".hpp";
            else if(type.contains("Заголовок")) target += ".h";
            else target += type.contains("C++") ? ".cpp" : type.contains("C (.c)") ? ".c" : type.contains("README") ? ".md" : ".txt";
        }
        if (QFileInfo::exists(target)) { QMessageBox::warning(this,"Уже существует","Выберите другое имя."); return; }
        QFile file(target); if (!file.open(QIODevice::WriteOnly|QIODevice::Text)) { QMessageBox::warning(this,"Ошибка",file.errorString()); return; }
        QString starter;
        if(target.endsWith(".h")||target.endsWith(".hpp")) {
            const QString guard=QFileInfo(target).fileName().toUpper().replace(QRegularExpression("[^A-Z0-9]"),"_");
            starter="#ifndef "+guard+"\n#define "+guard+"\n\n// Объявления класса и функций\n\n#endif // "+guard+"\n";
        } else if (target.endsWith(".cpp")) starter="#include <iostream>\n\nint main()\n{\n    std::cout << \"Hello, Capricorn!\" << std::endl;\n    return 0;\n}\n";
        else if (target.endsWith(".c")) starter="#include <stdio.h>\n\nint main(void)\n{\n    printf(\"Hello, Capricorn!\\n\");\n    return 0;\n}\n";
        else if (target.endsWith(".md")) starter="# " + QFileInfo(target).completeBaseName() + "\n\nОписание проекта.\n";
        file.write(starter.toUtf8()); file.close(); loadFile(target);
    }
    createPanel->hide(); refreshProjectTree();
}
void MainWindow::refreshProjectTree() {
    fileTree->clear();
    if (projectFolder.isEmpty()) return;
    auto *root=new QTreeWidgetItem(fileTree,{QFileInfo(projectFolder).fileName()}); root->setData(0,Qt::UserRole,projectFolder); root->setExpanded(true);
    root->setIcon(0,style()->standardIcon(QStyle::SP_DirIcon));
    std::function<void(QTreeWidgetItem*,const QString&)> addEntries=[&](QTreeWidgetItem *parent,const QString &folder){
        const QFileInfoList entries=QDir(folder).entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot,QDir::DirsFirst|QDir::Name);
        for(const QFileInfo &info:entries){
            if(info.fileName()==".git") continue;
            auto *item=new QTreeWidgetItem(parent,{info.fileName()}); item->setData(0,Qt::UserRole,info.absoluteFilePath());
            if(info.isDir()){item->setIcon(0,style()->standardIcon(QStyle::SP_DirIcon)); addEntries(item,info.absoluteFilePath());}
            else item->setIcon(0,style()->standardIcon(QStyle::SP_FileIcon));
        }
    }; addEntries(root,projectFolder);
}

QString MainWindow::gitRoot() const {
    if(projectFolder.isEmpty()) return QString();
    QProcess probe;
    probe.setWorkingDirectory(projectFolder);
    probe.start("git",{"rev-parse","--show-toplevel"});
    if(!probe.waitForFinished(2500)||probe.exitCode()!=0) return QString();
    return QDir::cleanPath(QString::fromLocal8Bit(probe.readAllStandardOutput()).trimmed());
}

void MainWindow::runGit(const QStringList &arguments,const QString &label,bool refreshMarkers) {
    if(gitProcess->state()!=QProcess::NotRunning) { QMessageBox::information(this,"Git","Дождитесь завершения текущей Git-команды."); return; }
    const QString root=gitRoot();
    if(root.isEmpty()) { QMessageBox::warning(this,"Git","Откройте папку Git-репозитория."); return; }
    for(auto it=editors.begin();it!=editors.end();++it){
        const QString path=it.key();
        if(!modifiedFiles.contains(path)) continue;
        if(QFileInfo(path).isFile()&&!saveEditorToPath(it.value(),path)) return;
    }
    if(refreshMarkers) updateGitLineMarkers();
    appendOutput(QString("\n$ git %1\n").arg(arguments.join(" ")));
    gitProcess->setWorkingDirectory(root);
    gitProcess->start("git",arguments);
    statusBar()->showMessage(label+": выполняется…");
}

void MainWindow::cloneRepository() {
    bool ok=false;
    const QString url=QInputDialog::getText(this,"Клонировать репозиторий","URL HTTPS или SSH:",QLineEdit::Normal,QString(),&ok).trimmed();
    if(!ok||url.isEmpty()) return;
    const QString target=QFileDialog::getExistingDirectory(this,"Папка для клона",QDir::homePath());
    if(target.isEmpty()) return;
    const QStringList parts=url.split('/',Qt::SkipEmptyParts);
    QString name=parts.isEmpty()?QString("repository"):parts.last();
    if(name.endsWith(".git")) name.chop(4);
    if(gitProcess->state()!=QProcess::NotRunning) return;
    gitProcess->setWorkingDirectory(target);
    appendOutput(QString("\n$ git clone %1\n").arg(url));
    gitProcess->start("git",{"clone",url,QDir(target).filePath(name)});
    connect(gitProcess,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this,target,name](int code,QProcess::ExitStatus status){
        if(status==QProcess::NormalExit&&code==0){ projectFolder=QDir::cleanPath(QDir(target).filePath(name)); refreshProjectTree(); statusBar()->showMessage("Репозиторий склонирован: "+projectFolder); }
    },Qt::SingleShotConnection);
}
QString MainWindow::githubCliPath() const {
    const QString bundled=QDir(QCoreApplication::applicationDirPath()).filePath("tools/gh");
    if(QFileInfo::exists(bundled)&&QFileInfo(bundled).isExecutable()) return bundled;
    const QString appData=QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath("tools/gh");
    if(QFileInfo::exists(appData)&&QFileInfo(appData).isExecutable()) return appData;
    return QStandardPaths::findExecutable("gh");
}

bool MainWindow::githubAuthenticated() const {
    return !githubCliPath().isEmpty() && !githubUser.trimmed().isEmpty();
}

void MainWindow::updateGitHubMenu() {
    if(!gitAccountAction) return;
    const QString user=githubUser.trimmed();
    if(gitLogoutAction) gitLogoutAction->setVisible(!user.isEmpty());
    if(user.isEmpty()) {
        gitAccountAction->setText("Подключить GitHub…");
        gitAccountAction->setToolTip("Войти в GitHub");
        return;
    }
    gitAccountAction->setText(user);
    gitAccountAction->setToolTip("Открыть профиль GitHub: "+user);
}

void MainWindow::githubLogout() {
    if(githubUser.isEmpty()) return;
    const QString gh=githubCliPath();
    if(gh.isEmpty()){ QMessageBox::warning(this,"GitHub","GitHub CLI не найден."); return; }
    if(gitProcess->state()!=QProcess::NotRunning) return;
    if(QMessageBox::question(this,"GitHub","Выйти из аккаунта "+githubUser+"?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    auto *logout=new QProcess(this);
    connect(logout,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this,logout](int code,QProcess::ExitStatus status){
        if(status==QProcess::NormalExit&&code==0){
            githubUser.clear();
            QSettings("Capricorn","Capricorn").remove("github/user");
            QSettings("Capricorn","Capricorn").remove("github/connected");
            updateGitHubMenu();
            statusBar()->showMessage("Выход из GitHub выполнен");
        } else {
            QMessageBox::warning(this,"GitHub","Не удалось выйти из аккаунта.");
        }
        logout->deleteLater();
    });
    connect(logout,&QProcess::errorOccurred,this,[this,logout](QProcess::ProcessError error){
        if(error==QProcess::FailedToStart){ QMessageBox::warning(this,"GitHub",logout->errorString()); logout->deleteLater(); }
    });
    if(gitLogoutAction) gitLogoutAction->setEnabled(false);
    connect(logout,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this](int,QProcess::ExitStatus){ if(gitLogoutAction) gitLogoutAction->setEnabled(true); });
    connect(logout,&QProcess::errorOccurred,this,[this](QProcess::ProcessError){ if(gitLogoutAction) gitLogoutAction->setEnabled(true); });
    logout->start(gh,{"auth","logout","--hostname","github.com","--user",githubUser});
}

void MainWindow::gitPull(){
    const QString root=gitRoot();
    if(root.isEmpty()){ QMessageBox::warning(this,"Git","Откройте папку Git-репозитория."); return; }
    bool ok=false;
    const QStringList branches={"Текущая ветка (upstream по умолчанию)","Указать удалённый репозиторий и ветку"};
    const QString choice=QInputDialog::getItem(this,"Pull","Что загрузить:",branches,0,false,&ok);
    if(!ok) return;
    QStringList arguments={"pull","--no-rebase"};
    if(choice==branches[1]){
        const QString remote=QInputDialog::getText(this,"Pull","Имя remote (обычно origin):",QLineEdit::Normal,"origin",&ok).trimmed();
        if(!ok||remote.isEmpty()) return;
        const QString branch=QInputDialog::getText(this,"Pull","Имя ветки:",QLineEdit::Normal,QString(),&ok).trimmed();
        if(!ok||branch.isEmpty()) return;
        arguments << remote << branch;
    }
    if(gitProcess->state()!=QProcess::NotRunning) return;
    connect(gitProcess,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this](int code,QProcess::ExitStatus status){
        if(status==QProcess::NormalExit&&code==0) reloadOpenFilesFromDisk();
    },Qt::SingleShotConnection);
    runGit(arguments,"Pull");
}
void MainWindow::gitStatus(){runGit({"status","--short","--branch"},"Git status");}
void MainWindow::gitCommitPush(){
    bool ok=false;
    const QString message=QInputDialog::getText(this,"Commit и Push","Сообщение коммита:",QLineEdit::Normal,QString(),&ok).trimmed();
    if(!ok||message.isEmpty()) return;
    const QString root=gitRoot();
    if(root.isEmpty()){ QMessageBox::warning(this,"Git","Откройте папку Git-репозитория."); return; }
    if(!githubAuthenticated()) {
        QMessageBox::information(this,"GitHub","Сначала войдите в GitHub через меню Git.");
        return;
    }
    if(gitProcess->state()!=QProcess::NotRunning) return;
    for(auto it=editors.begin();it!=editors.end();++it)
        if(modifiedFiles.contains(it.key())&&QFileInfo(it.key()).isFile()&&!saveEditorToPath(it.value(),it.key())) return;

    gitProcess->setWorkingDirectory(root);
    appendOutput("\n$ git add -A\n");
    gitProcess->start("git",{"add","-A"});
    connect(gitProcess,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this,message,root](int addCode,QProcess::ExitStatus addStatus){
        if(addStatus!=QProcess::NormalExit||addCode!=0){ appendOutput("\nCommit aborted: git add failed.\n"); return; }
        appendOutput("\n$ git commit -m \""+message+"\"\n");
        gitProcess->setWorkingDirectory(root);
        gitProcess->start("git",{"commit","-m",message});
        connect(gitProcess,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this,root](int commitCode,QProcess::ExitStatus commitStatus){
            if(commitStatus!=QProcess::NormalExit||commitCode!=0){ appendOutput("\nCommit failed; push was not run.\n"); return; }
            appendOutput("\n$ git push\n");
            gitProcess->setWorkingDirectory(root);
            gitProcess->start("git",{"push"});
            connect(gitProcess,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this](int pushCode,QProcess::ExitStatus pushStatus){
                const bool success=pushStatus==QProcess::NormalExit&&pushCode==0;
                appendOutput(success?"\nCommit and push completed.\n":"\nPush failed; see Git output above.\n");
                statusBar()->showMessage(success?"Commit и Push выполнены":"Ошибка Push — см. терминал");
                updateGitLineMarkers();
            },Qt::SingleShotConnection);
        },Qt::SingleShotConnection);
    },Qt::SingleShotConnection);
}
void MainWindow::githubLogin(){
    const QString gh=githubCliPath();
    if(!githubUser.isEmpty()) {
        QDesktopServices::openUrl(QUrl("https://github.com/"+githubUser));
        return;
    }
    if(gh.isEmpty()){
        QMessageBox::warning(this,"GitHub","Встроенный GitHub CLI не найден. Для поставки без установки добавьте исполняемый файл tools/gh рядом с Capricorn.");
        return;
    }
    if(gitProcess->state()!=QProcess::NotRunning) return;
    appendOutput("\n$ gh auth login --web\n");
    gitProcess->setProperty("githubLogin",true);
    gitProcess->start(gh,{"auth","login","--web","--git-protocol","https"});
    connect(gitProcess,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[this,gh](int code,QProcess::ExitStatus status){
        gitProcess->setProperty("githubLogin",false);
        if(status==QProcess::NormalExit&&code==0){
            QProcess setupGit;
            setupGit.start(gh,{"auth","setup-git"});
            setupGit.waitForFinished(5000);
            appendOutput(QString::fromLocal8Bit(setupGit.readAllStandardOutput()));
            appendOutput(QString::fromLocal8Bit(setupGit.readAllStandardError()));
            QProcess who;
            who.start(gh,{"api","user","--hostname","github.com","--jq",".login"});
            if(who.waitForFinished(5000)) githubUser=QString::fromLocal8Bit(who.readAllStandardOutput()).trimmed();
            QSettings("Capricorn","Capricorn").setValue("github/user",githubUser);
            updateGitHubMenu();
            statusBar()->showMessage(githubUser.isEmpty()?"GitHub подключён":"GitHub: "+githubUser);
        }
    },Qt::SingleShotConnection);
}

void MainWindow::reloadOpenFilesFromDisk(){
    for(auto it=editors.begin();it!=editors.end();++it){
        const QString path=it.key();
        if(path.isEmpty()||!QFileInfo(path).isFile()) continue;
        QFile file(path);
        if(!file.open(QIODevice::ReadOnly|QIODevice::Text)) continue;
        CodeEditor *code=it.value();
        const QSignalBlocker blocker(code);
        code->setPlainText(QString::fromUtf8(file.readAll()));
        code->document()->setModified(false);
        modifiedFiles.remove(path);
        updateTab(tabs->indexOf(code));
    }
    refreshProjectTree();
    updateGitLineMarkers();
}

void MainWindow::updateEditorGitMarkers(CodeEditor *codeEditor) {
    if(!codeEditor) return;
    const QString path=codeEditor->property("path").toString();
    if(path.isEmpty()||projectFolder.isEmpty()) return;
    const QString root=gitRoot(); if(root.isEmpty()) return;
    const QString relative=QDir(root).relativeFilePath(path);
    QProcess diff; diff.setWorkingDirectory(root);
    diff.start("git",{"diff","--no-ext-diff","--unified=0","HEAD","--",relative});
    if(!diff.waitForFinished(3000)||diff.exitCode()!=0) return;
    QSet<int> lines;
    const QString outputText=QString::fromLocal8Bit(diff.readAllStandardOutput());
    static const QRegularExpression hunk("@@ -\\d+(?:,\\d+)? \\+(\\d+)(?:,(\\d+))? @@");
    for(const QString &line:outputText.split('\n')){
        const auto match=hunk.match(line); if(!match.hasMatch()) continue;
        const int start=match.captured(1).toInt(); const int count=match.captured(2).isEmpty()?1:match.captured(2).toInt();
        for(int n=0;n<count;++n) lines.insert(start+n);
    }
    gitChangedLines.insert(path,lines);
    codeEditor->setGitChangedLines(lines);
}
void MainWindow::updateGitLineMarkers(){
    for(auto it=editors.begin();it!=editors.end();++it) updateEditorGitMarkers(it.value());
    if(!projectFolder.isEmpty()) refreshProjectTree();
}
void MainWindow::createProjectFile() {
    if(projectFolder.isEmpty()) {
        QMessageBox::information(this,"Создать файл","Сначала откройте папку проекта кнопкой «Открыть» в панели проекта.");
        return;
    }
    toggleCreatePanel();
    if(createPanel->isVisible()) {
        createPanel->raise();
        createPanel->activateWindow();
    }
}
void MainWindow::createProjectFolder() {
    if (projectFolder.isEmpty()) { chooseProjectFolder(); if (projectFolder.isEmpty()) return; }
    const QString name = QInputDialog::getText(this, "Создать папку", "Имя папки:");
    if (name.trimmed().isEmpty()) return;
    if (!QDir(projectFolder).mkdir(name.trimmed())) {
        QMessageBox::warning(this, "Ошибка", "Не удалось создать папку.");
        return;
    }
    refreshProjectTree();
}
void MainWindow::loadFile(const QString &path) {
    if (editors.contains(path)) { tabs->setCurrentWidget(editors.value(path)); return; }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) { QMessageBox::warning(this,"Ошибка",file.errorString()); return; }
    createEditorTab(path, QString::fromUtf8(file.readAll()));
    modifiedFiles.remove(path); updateTab(tabs->currentIndex()); statusBar()->showMessage("Открыт: "+path);
}
void MainWindow::openFile() {
    const QString path=QFileDialog::getOpenFileName(this,"Открыть файл",projectFolder.isEmpty()?QDir::homePath():projectFolder,"Исходники и документы (*.cpp *.h *.hpp *.cc *.c *.md *.txt);;Все файлы (*)");
    if(!path.isEmpty()) loadFile(path);
}
void MainWindow::chooseProjectFolder() {
    const QString folder=QFileDialog::getExistingDirectory(this,"Выбрать папку проекта",projectFolder.isEmpty()?QDir::homePath():projectFolder);
    if(folder.isEmpty()) return;
    projectFolder=QDir::cleanPath(folder);
    QSettings("Capricorn","Capricorn").setValue("project/lastFolder", projectFolder);
    refreshProjectTree(); statusBar()->showMessage("Проект: "+projectFolder); setWindowTitle(QFileInfo(projectFolder).fileName()+" — Capricorn");
}
void MainWindow::openTreeFile(QTreeWidgetItem *item, int) {
    const QString path=item->data(0,Qt::UserRole).toString();
    if(QFileInfo(path).isFile()) loadFile(path);
}
bool MainWindow::saveEditorToPath(CodeEditor *codeEditor, const QString &path) {
    if (!codeEditor || path.isEmpty()) return false;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Ошибка сохранения", file.errorString());
        return false;
    }
    file.write(codeEditor->toPlainText().toUtf8());
    file.close();
    const QString previousFile = currentFile;
    currentFile = path;
    modifiedFiles.remove(path);
    const int index = tabs->indexOf(codeEditor);
    if (index >= 0) updateTab(index);
    setWindowTitle(QFileInfo(path).fileName() + " — Capricorn");
    if (!projectFolder.isEmpty()) refreshProjectTree();
    Q_UNUSED(previousFile);
    return true;
}
bool MainWindow::saveToPath(const QString &path) {
    return saveEditorToPath(editor, path);
}
void MainWindow::saveFile() {
    QString path=currentFile;
    if(path.isEmpty()) {
        if(!projectFolder.isEmpty()) {
            const QString name=QInputDialog::getText(this,"Сохранить новый файл","Имя файла (например, main.cpp):",QLineEdit::Normal,"main.cpp");
            if(name.isEmpty()) return;
            path=QDir(projectFolder).filePath(name);
        } else path=QFileDialog::getSaveFileName(this,"Сохранить файл",QDir::homePath()+"/main.cpp","Source files (*.cpp *.c *.h);;Markdown (*.md);;Text (*.txt)");
    }
    if(!path.isEmpty()) saveToPath(path);
}
void MainWindow::executeConsoleCommand() {
    const QString command = consoleInput->text().trimmed();
    if (command.isEmpty()) return;
    consoleInput->clear();
    consoleOutput->moveCursor(QTextCursor::End);
    consoleOutput->insertPlainText(QString("$ %1\n").arg(command));
    if (consoleProcess->state() != QProcess::NotRunning) {
        consoleOutput->appendPlainText("[дождитесь завершения текущей команды]");
        return;
    }
    consoleProcess->setWorkingDirectory(projectFolder.isEmpty() ? QDir::homePath() : projectFolder);
    connect(consoleProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error){
        if (error == QProcess::FailedToStart)
            consoleOutput->appendPlainText("[ошибка запуска оболочки: " + consoleProcess->errorString() + "]");
    }, Qt::SingleShotConnection);
    consoleProcess->start("/bin/sh", {"-c", command});
}

void MainWindow::appendOutput(const QString &text) { output->moveCursor(QTextCursor::End); output->insertPlainText(text); output->moveCursor(QTextCursor::End); }
bool MainWindow::compileCurrentFile() {
    if(process->state()!=QProcess::NotRunning||debugger->state()!=QProcess::NotRunning) { appendOutput("Сначала остановите текущий процесс.\n"); return false; }
    if(currentFile.isEmpty()) { if(projectFolder.isEmpty()) { appendOutput("Сначала откройте папку проекта, чтобы сохранить исходник.\n"); return false; } saveFile(); }
    if(currentFile.isEmpty()||!saveToPath(currentFile)) return false;
    const QString suffix=QFileInfo(currentFile).suffix().toLower();
    if(suffix!="cpp"&&suffix!="cc"&&suffix!="cxx"&&suffix!="c") { appendOutput("Сборка доступна только для исходников .c/.cpp.\n"); return false; }
    executablePath=QFileInfo(currentFile).absolutePath()+"/"+QFileInfo(currentFile).completeBaseName()+"_capricorn";
    output->clear(); appendOutput("$ g++ -std=c++17 -g -O0 \""+currentFile+"\" -o \""+executablePath+"\"\n");
    const QString compiler=suffix=="c"?"gcc":"g++";
    QStringList args; if(suffix=="c") args={"-g","-O0",currentFile,"-o",executablePath}; else args={"-std=c++17","-g","-O0",currentFile,"-o",executablePath};
    process->setWorkingDirectory(QFileInfo(currentFile).absolutePath()); process->start(compiler,args);
    if(!process->waitForStarted(1500)) { appendOutput("Не удалось запустить компилятор: "+process->errorString()+"\n"); return false; }
    if(!process->waitForFinished(15000)) { process->kill(); process->waitForFinished(); appendOutput("Превышено время сборки.\n"); return false; }
    const QString compilerOutput=QString::fromLocal8Bit(process->readAllStandardOutput())+QString::fromLocal8Bit(process->readAllStandardError());
    if(!compilerOutput.isEmpty()) appendOutput(compilerOutput);
    if(process->exitStatus()!=QProcess::NormalExit||process->exitCode()!=0) { appendOutput(QString("Сборка завершилась с ошибкой (код %1).\n").arg(process->exitCode())); return false; }
    appendOutput("Сборка успешна.\n"); return true;
}
void MainWindow::build() { compileCurrentFile(); }
void MainWindow::runProgram() {
    if(!compileCurrentFile()) return;
    appendOutput("\n$ Запуск программы\n"); process->setWorkingDirectory(QFileInfo(currentFile).absolutePath()); process->start(executablePath);
    updateDebugState("Программа запускается","#e5b454");
}
void MainWindow::addBreakpoint() {
    const int line=editor->textCursor().blockNumber()+1;
    if(breakpoints.contains(line)) { breakpoints.removeAll(line); appendOutput(QString("Брейкпоинт убран: строка %1\n").arg(line)); }
    else { breakpoints.append(line); appendOutput(QString("Брейкпоинт установлен: строка %1\n").arg(line)); }
}
void MainWindow::updateDebugState(const QString &state,const QString &color) {
    debugStateLabel->setText(state); debugStateLabel->setStyleSheet(QString("QLabel { padding:7px; color:%1; font-weight:bold; }").arg(color));
}
void MainWindow::continueDebugging() {
    if(debugger->state()==QProcess::NotRunning) return;
    debugger->write("-exec-continue\n"); updateDebugState("Программа продолжается","#56d68b");
    continueButton->setEnabled(false); stopButton->setEnabled(true);
}
void MainWindow::stopDebugging() {
    if(debugger->state()!=QProcess::NotRunning) { debugger->write("-exec-interrupt\n"); debugger->write("-gdb-exit\n"); }
    if(process->state()!=QProcess::NotRunning) process->kill();
    updateDebugState("Остановка запрошена","#ff6b6b"); continueButton->setEnabled(false); stopButton->setEnabled(false);
}
void MainWindow::startDebugging() {
    if(!compileCurrentFile()) return;
    output->clear(); appendOutput("$ gdb --quiet --interpreter=mi2 \""+executablePath+"\"\n");
    debugger->setWorkingDirectory(QFileInfo(currentFile).absolutePath()); debugger->start("gdb",{"--quiet","--interpreter=mi2",executablePath});
    if(!debugger->waitForStarted(1500)) { appendOutput("Не удалось запустить gdb: "+debugger->errorString()+"\n"); return; }
    for(int line:breakpoints) debugger->write(QString("-break-insert \"%1:%2\"\n").arg(currentFile).arg(line).toUtf8());
    debugger->write("-exec-run\n"); updateDebugState("Программа запущена","#e5b454"); continueButton->setEnabled(true); stopButton->setEnabled(true);
}
void MainWindow::debuggerReady() {
    const QString text=QString::fromLocal8Bit(debugger->readAllStandardOutput())+QString::fromLocal8Bit(debugger->readAllStandardError());
    if(text.isEmpty()) return; appendOutput(text);
    static const QRegularExpression stopped("\\*stopped,[^\\n]*?frame=\\{[^}]*?line=\\\"(\\d+)\\\"");
    const auto match=stopped.match(text);
    if(match.hasMatch()) {
        const int line=match.captured(1).toInt()-1; const QTextBlock block=editor->document()->findBlockByNumber(line);
        if(block.isValid()) { QTextCursor cursor(block); editor->setTextCursor(cursor); editor->centerCursor(); statusBar()->showMessage(QString("GDB остановился на строке %1").arg(line+1)); }
        updateDebugState("Остановлено на брейкпоинте","#ff6b6b"); continueButton->setEnabled(true); stopButton->setEnabled(true);
    } else if(text.contains("*running")) { updateDebugState("Программа продолжается","#56d68b"); continueButton->setEnabled(false); stopButton->setEnabled(true); }
}
void MainWindow::debuggerFinished(int code,QProcess::ExitStatus) {
    appendOutput(QString("\n[GDB завершён, код %1]\n").arg(code)); updateDebugState("Отладка завершена","#aab2c5"); continueButton->setEnabled(false); stopButton->setEnabled(false);
}
