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

struct Meaning {
    int id;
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

struct LanguageData {
    std::vector<Expression> expressions;
    std::vector<Meaning> meanings;
    std::vector<LanguageOption> expressionTypes;
    std::vector<LanguageOption> partsOfSpeech;
    std::vector<LanguageOption> usageGoals;
};

#endif // DESKTOP_LANGUAGE_H
