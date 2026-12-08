#ifndef DESKTOP_LANGUAGEVIEW_H
#define DESKTOP_LANGUAGEVIEW_H

#include "../models/Language.h"

#include <QWidget>

class ApiClient;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QScrollArea;
class QVBoxLayout;

class LanguageView final : public QWidget {
public:
    explicit LanguageView(ApiClient &apiClient, QWidget *parent = nullptr);
    void createMeaning();

private:
    void refresh();
    void renderMeanings();
    void filterMeanings();
    QWidget *createMeaningSection(const Meaning &meaning, QWidget *parent);
    void showWordDetails(const Word *word);
    void editMeaning(int id, const QString &title);
    void editWord(int meaningId, Word word);

    ApiClient &apiClient;
    QLineEdit *search;
    QScrollArea *list;
    QVBoxLayout *meaningRows = nullptr;
    QLabel *listMessage = nullptr;
    QWidget *details;
    QLabel *detailsTitle;
    QPlainTextEdit *exampleSentence;
    QPlainTextEdit *explanation;
    std::vector<Meaning> meanings;
    int selectedWordId = 0;
    quint64 requestId = 0;
};

#endif // DESKTOP_LANGUAGEVIEW_H
