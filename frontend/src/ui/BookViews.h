#ifndef FRONTEND_BOOKVIEWS_H
#define FRONTEND_BOOKVIEWS_H

#include "../models/Book.h"

#include <QWidget>

#include <functional>

class ApiClient;
class BookTextBrowser;
class ChapterSearchModel;
class ChapterTreeModel;
class QLabel;
class QListWidget;
class QMenu;
class QPushButton;
class QShowEvent;
class QStackedLayout;
class QToolButton;
class QTreeView;

class BooksView final : public QWidget {
    Q_OBJECT

public:
    explicit BooksView(ApiClient &apiClient, QWidget *parent = nullptr);

signals:
    void bookRequested(const QString &id, const QString &title);

private:
    void importBook(QPushButton &button);
    void refresh();

    ApiClient &apiClient;
    QListWidget *list;
    QLabel *emptyLabel;
    int listRequest = 0;
};

class BookReader final : public QWidget {
public:
    BookReader(ApiClient &apiClient, const QString &id, QWidget *parent = nullptr);
    void saveBeforeClose(std::function<void()> continuation);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void load(const Book &book);
    void selectChapter(int index);
    void syncChapterSelection();
    void loadSelectedChapter();
    void refreshAnnotations();
    void renderAnnotations();
    void extendReaderMenu(QMenu &menu, int clickedPosition);
    void saveAnnotation(const BookAnnotation &annotation, std::optional<LiteraryEntryKind> kind = std::nullopt);
    void clearTextSelection();
    void saveChapter();

    ApiClient &apiClient;
    QString bookId;
    QString epubFile;
    QLabel *status;
    QTreeView *navigation;
    ChapterTreeModel *chapters;
    ChapterSearchModel *chapterFilter;
    QToolButton *previousButton;
    QToolButton *nextButton;
    QStackedLayout *readingPages;
    BookTextBrowser *browser;
    int selectedChapter = -1;
    int currentChapter = -1;
    int savedChapter = -1;
    int chapterTextStart = 0;
    int annotationRequest = 0;
    QList<BookAnnotation> annotations;
    bool loadingChapter = false;
    bool syncingChapterSelection = false;
    bool saving = false;
    QList<std::function<void()>> closeContinuations;
};

#endif // FRONTEND_BOOKVIEWS_H
