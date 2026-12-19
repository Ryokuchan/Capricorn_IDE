#include "cpphighlighter.h"

#include <QColor>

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
