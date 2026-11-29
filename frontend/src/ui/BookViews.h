#ifndef FRONTEND_BOOKVIEWS_H
#define FRONTEND_BOOKVIEWS_H

#include <QWidget>

#include <functional>

class ApiClient;
class ChapterListModel;
class QLabel;
class QListView;
class QListWidget;
class QPushButton;
class QTextBrowser;
struct Book;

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

private:
    void load(const Book &book);
    void selectChapter(int index);
    void loadSelectedChapter();
    void saveChapter();

    ApiClient &apiClient;
    QString bookId;
    QString epubFile;
    QLabel *status;
    QListView *navigation;
    ChapterListModel *chapters;
    QPushButton *previousButton;
    QPushButton *nextButton;
    QTextBrowser *browser;
    int selectedChapter = -1;
    int currentChapter = -1;
    int savedChapter = -1;
    bool loadingChapter = false;
    bool saving = false;
    QList<std::function<void()>> closeContinuations;
};

#endif // FRONTEND_BOOKVIEWS_H
