#include "codeeditor.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QKeyEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>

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
