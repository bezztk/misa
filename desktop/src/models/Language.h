#ifndef DESKTOP_LANGUAGE_H
#define DESKTOP_LANGUAGE_H

#include <QString>

#include <vector>

struct LanguageContext {
    int id;
    QString name;
};

struct Meaning {
    int id;
    int contextId;
    QString title;
};

struct LanguageOption {
    int id;
    QString name;
};

struct Expression {
    int id = 0;
    int meaningId = 0;
    QString content;
    QString englishVariant;
    int usageGoalId = 1;
};

struct LanguageData {
    std::vector<Expression> expressions;
    std::vector<LanguageContext> contexts;
    std::vector<Meaning> meanings;
    std::vector<LanguageOption> usageGoals;
};

struct ExpressionReplacement {
    int id;
    QString sourceExpression;
    QString replacementExpression;
    bool isDone;
};

#endif // DESKTOP_LANGUAGE_H
