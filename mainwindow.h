#pragma once

#include <QMainWindow>
#include <QCompleter>
#include <QProcess>
#include <QMap>
#include <QSet>

#include "codeeditor.h"
#include "cpphighlighter.h"

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTabWidget;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class QWidget;

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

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
