#ifndef FRONTEND_BOOKVIEWS_H
#define FRONTEND_BOOKVIEWS_H

#include "../models/Book.h"
#include "../models/TextEntry.h"

#include <QWidget>

#include <functional>

class ApiClient;
class BookTextBrowser;
class ChapterTreeModel;
class QAction;
class QLabel;
class QListWidget;
class QMenu;
class QShowEvent;
class QStackedLayout;
class QTextCursor;
class QToolButton;
class QTreeView;

class BooksView final : public QWidget {
    Q_OBJECT

public:
    explicit BooksView(ApiClient &apiClient, QWidget *parent = nullptr);
    void importBook(QAction &action);

signals:
    void bookRequested(const QString &id, const QString &title);

private:
    void refresh();

    ApiClient &apiClient;
    QListWidget *list;
    QLabel *emptyLabel;
    int listRequest = 0;
};

class BookReader final : public QWidget {
public:
    BookReader(ApiClient &apiClient, const QString &id, QWidget *parent = nullptr);
    void openTextEntry(const TextEntry &entry);
    void saveBeforeClose(std::function<void()> continuation);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void load(const Book &book);
    void selectChapter(int index, bool advanceBookmark = false);
    void syncChapterSelection();
    void loadSelectedChapter();
    void refreshTextEntries();
    void renderTextEntries();
    QTextCursor cursorForPosition(const TextPosition &position) const;
    void revealTextEntry();
    void extendReaderMenu(QMenu &menu, int clickedPosition);
    void clearTextSelection();
    void setBookmark(int index);
    void updateBookmarkButton();
    void savePendingBookmark();

    ApiClient &apiClient;
    QString bookId;
    QString bookAuthor;
    QString epubFile;
    QLabel *status;
    QTreeView *navigation;
    ChapterTreeModel *chapters;
    QToolButton *bookmarkButton;
    QToolButton *previousButton;
    QToolButton *nextButton;
    QStackedLayout *readingPages;
    BookTextBrowser *browser;
    int selectedChapter = -1;
    int currentChapter = -1;
    int chapterTextStart = 0;
    int textEntriesRequest = 0;
    QList<TextEntry> textEntries;
    std::optional<TextEntry> pendingTextEntry;
    std::optional<int> pendingBookmark;
    bool loadingChapter = false;
    bool syncingChapterSelection = false;
    bool advanceBookmarkOnLoad = false;
    bool savingBookmark = false;
    QList<std::function<void()>> closeContinuations;
};

#endif // FRONTEND_BOOKVIEWS_H
