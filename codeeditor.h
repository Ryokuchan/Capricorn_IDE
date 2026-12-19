#pragma once

#include <QPlainTextEdit>
#include <QSet>

class QCompleter;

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
