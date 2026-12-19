#pragma once

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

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
