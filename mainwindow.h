#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QPlainTextEdit>
#include <QProcess>
#include <QCompleter>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QRegularExpression>
#include <QVector>
#include <QFileSystemModel>
#include <QTreeWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QTabWidget>
#include <QMap>
#include <QSet>
#include <QToolButton>
#include <QLabel>
#include <QTextEdit>
#include <QTextBlockUserData>

class QAction;

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit CodeEditor(QWidget *parent = nullptr);
    void setCompleter(QCompleter *completer);
    QCompleter *completer() const { return m_completer; }
    void setGitChangedLines(const QSet<int> &lines) { m_gitChangedLines = lines; viewport()->update(); }
protected:
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
private:
    QCompleter *m_completer = nullptr;
    QSet<int> m_gitChangedLines;
};

class CppHighlighter : public QSyntaxHighlighter
{
public:
    explicit CppHighlighter(QTextDocument *parent);
protected:
    void highlightBlock(const QString &text) override;
private:
    struct Rule { QRegularExpression pattern; QTextCharFormat format; };
    QVector<Rule> rules;
    QTextCharFormat commentFormat;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();
private slots:
    void createProjectFile();
    void openFile();
    void saveFile();
    void chooseProjectFolder();
    void createProjectFolder();
    void toggleCreatePanel();
    void createFromPanel();
    void openTreeFile(QTreeWidgetItem *item, int column);
    void switchTab(int index);
    void closeTab(int index);
    void build();
    void runProgram();
    void startDebugging();
    void debuggerReady();
    void debuggerFinished(int, QProcess::ExitStatus);
    void addBreakpoint();
    void continueDebugging();
    void stopDebugging();
    void cloneRepository();
    void gitPull();
    void gitCommitPush();
    void gitStatus();
    void githubLogin();
    void githubLogout();
    void updateGitHubMenu();
    void updateGitLineMarkers();
    void reloadOpenFilesFromDisk();
    void executeConsoleCommand();
private:
    bool saveToPath(const QString &path);
    bool saveEditorToPath(CodeEditor *codeEditor, const QString &path);
    bool compileCurrentFile();
    void appendOutput(const QString &text);
    void loadFile(const QString &path);
    void createEditorTab(const QString &path, const QString &contents);
    void setActiveEditor(CodeEditor *codeEditor);
    void updateTab(int index);
    void updateDebugState(const QString &state, const QString &color);
    void refreshProjectTree();
    QString gitRoot() const;
    QString githubCliPath() const;
    bool githubAuthenticated() const;
    void runGit(const QStringList &arguments, const QString &label, bool refreshMarkers = true);
    void updateEditorGitMarkers(CodeEditor *codeEditor);
    Ui::MainWindow *ui;
    CodeEditor *editor;
    QPlainTextEdit *output;
    QLineEdit *consoleInput;
    QPlainTextEdit *consoleOutput;
    QProcess *consoleProcess;
    QCompleter *completer;
    CppHighlighter *highlighter;
    QProcess *process;
    QProcess *debugger;
    QProcess *gitProcess;
    QTreeWidget *fileTree;
    QWidget *createPanel;
    QComboBox *createType;
    QLineEdit *createName;
    QTabWidget *tabs;
    QWidget *debugPopup;
    QToolButton *continueButton;
    QToolButton *stopButton;
    QLabel *debugStateLabel;
    QAction *gitAccountAction = nullptr;
    QAction *gitLogoutAction = nullptr;
    QString currentFile;
    QString projectFolder;
    QString executablePath;
    QMap<QString, CodeEditor*> editors;
    QMap<QString, CppHighlighter*> highlighters;
    QSet<QString> modifiedFiles;
    QMap<QString, QVector<int>> fileBreakpoints;
    QVector<int> breakpoints;
    QMap<QString, QSet<int>> gitChangedLines;
    QString githubUser;
};
#endif // MAINWINDOW_H
