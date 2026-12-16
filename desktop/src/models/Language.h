#ifndef DESKTOP_LANGUAGE_H
#define DESKTOP_LANGUAGE_H

#include <QString>

#include <array>
#include <iterator>
#include <vector>

inline constexpr int WordExpressionTypeId = 1;
inline constexpr int NeutralUsageGoalId = 1;

inline constexpr struct ExpressionLanguage {
    const char *code;
    const char *name;
} expressionLanguages[] = {{"de", "Deutsch"}, {"en", "Englisch"}, {"tr", "Türkisch"}};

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

struct ExpressionTranslation {
    QString content;
    QString exampleSentence;
    bool noDirectTranslation = false;
    int usageGoalId = NeutralUsageGoalId;
    bool isFavorite = false;
};

struct Expression {
    int id = 0;
    int meaningId = 0;
    int expressionTypeId = WordExpressionTypeId;
    int partOfSpeechId = 0;
    QString explanation;
    std::array<ExpressionTranslation, std::size(expressionLanguages)> translations;
};

struct ExpressionTranslationRow {
    QString content;
    bool noDirectTranslation;
    int usageGoalId;
    bool isFavorite;
    bool hasExampleSentence;
};

struct ExpressionRow {
    int id;
    int meaningId;
    int expressionTypeId;
    int partOfSpeechId;
    bool hasExplanation;
    std::array<ExpressionTranslationRow, std::size(expressionLanguages)> translations;
};

struct ExpressionDetails {
    Expression expression;
    qint64 relatedCount;
};

struct LanguageData {
    std::vector<ExpressionRow> expressions;
    std::vector<LanguageContext> contexts;
    std::vector<Meaning> meanings;
    std::vector<LanguageOption> expressionTypes;
    std::vector<LanguageOption> partsOfSpeech;
    std::vector<LanguageOption> usageGoals;
};

#endif // DESKTOP_LANGUAGE_H
