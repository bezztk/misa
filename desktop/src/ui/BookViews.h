#ifndef DESKTOP_BOOKVIEWS_H
#define DESKTOP_BOOKVIEWS_H

#include "ViewTemplate.h"
#include "../models/Book.h"
#include "../models/TextEntry.h"

#include <functional>
#include <optional>

class ApiClient;
class BookGrid;
class BookTextBrowser;
class ChapterTreeModel;
class WorkspaceManager;
class QAction;
class QComboBox;
class QEvent;
class QLabel;
class QMenu;
class QShowEvent;
class QStackedLayout;
class QTextCursor;
class QToolButton;
class QTreeView;

class BooksView final : public ViewTemplate {
    Q_OBJECT

public:
    BooksView(ApiClient &apiClient, WorkspaceManager &workspaceManager, QAction &importAction,
              QWidget *parent = nullptr);
    void importBook(QAction &action);

signals:
    void bookRequested(int id, const QString &title);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    QRect statusScrollRect(const QAbstractScrollArea &area) const override;

private:
    void refresh();
    void renderBooks();
    void updateGridWidth();
    void showBookMenu(const QPoint &position);
    void editMetadata(const Book &book);
    void changeCover(const Book &book);
    void deleteBook(const Book &book);

    ApiClient &apiClient;
    WorkspaceManager &workspaceManager;
    QWidget *libraryContent;
    QComboBox *statusFilter;
    QComboBox *sortOrder;
    BookGrid *list;
    QLabel *emptyLabel;
    QList<Book> books;
    int listRequest = 0;
    int renderRequest = 0;
};

class BookReader final : public QWidget {
public:
    BookReader(ApiClient &apiClient, int id, QWidget *parent = nullptr);
    void openTextEntry(const TextEntry &entry);
    void saveBeforeClose(std::function<void()> continuation);

protected:
    void showEvent(QShowEvent *event) override;

private:
    struct Bookmark {
        int chapter;
        int words;
        bool operator==(const Bookmark &) const = default;
    };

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
    void setBookmark(int index, int words);
    void updateBookmarkButton();
    void savePendingBookmark();
    void finishClosePreparation();

    ApiClient &apiClient;
    int bookId;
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
    QList<int> wordsBeforeChapter;
    QList<int> wordStarts;
    std::optional<TextEntry> pendingTextEntry;
    std::optional<Bookmark> pendingBookmark;
    int bookmarkedWords = 0;
    bool loadingChapter = false;
    bool syncingChapterSelection = false;
    bool advanceBookmarkOnLoad = false;
    bool savingBookmark = false;
    bool openingBook = true;
    QList<std::function<void()>> closeContinuations;
};

#endif // DESKTOP_BOOKVIEWS_H
