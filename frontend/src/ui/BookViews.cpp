#include "BookViews.h"

#include "../api/ApiClient.h"
#include "../books/Epub.h"
#include "MediaImages.h"
#include "Theme.h"

#include <QAbstractListModel>
#include <QDir>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QListView>
#include <QListWidget>
#include <QMessageBox>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTextBrowser>
#include <QTextDocument>
#include <QUuid>
#include <QVBoxLayout>
#include <QtConcurrentRun>

#include <algorithm>
#include <memory>
#include <utility>

namespace {
const QSize coverSize(120, 180);

QDir booksDirectory() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/Books");
}
}

class ChapterListModel final : public QAbstractListModel {
public:
    explicit ChapterListModel(QObject *parent) : QAbstractListModel(parent) {}

    int rowCount(const QModelIndex &parent = {}) const override {
        return parent.isValid() ? 0 : static_cast<int>(entries.size());
    }

    QVariant data(const QModelIndex &index, const int role) const override {
        if (index.isValid() && index.row() < entries.size()
            && (role == Qt::DisplayRole || role == Qt::ToolTipRole)) {
            return entries[index.row()].title;
        }
        return {};
    }

    void setChapters(QList<EpubChapter> chapters) {
        beginResetModel();
        entries = std::move(chapters);
        endResetModel();
    }

    const EpubChapter &chapter(const int row) const { return entries[row]; }

private:
    QList<EpubChapter> entries;
};

BooksView::BooksView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    const int padding = Theme::metric("spaceLg");
    layout->setContentsMargins(padding, padding, padding, padding);

    auto *importButton = new QPushButton(QIcon(":/assets/icons/add.png"), "EPUB importieren", this);
    layout->addWidget(importButton, 0, Qt::AlignLeft);
    connect(importButton, &QPushButton::clicked, this, [this, importButton] {
        importBook(*importButton);
    });

    emptyLabel = new QLabel("Noch keine Bücher importiert.", this);
    emptyLabel->hide();
    layout->addWidget(emptyLabel);
    list = new QListWidget(this);
    list->setAccessibleName("Importierte Bücher");
    list->setViewMode(QListView::IconMode);
    list->setMovement(QListView::Static);
    list->setResizeMode(QListView::Adjust);
    list->setUniformItemSizes(true);
    list->setWordWrap(true);
    list->setIconSize(coverSize);
    list->setGridSize({156, 228});
    list->setStyleSheet(Theme::style(Theme::flatList));
    layout->addWidget(list, 1);

    const auto openBook = [this](const QListWidgetItem *item) {
        emit bookRequested(item->data(Qt::UserRole).toString(), item->text());
    };
    connect(list, &QListWidget::itemClicked, this, openBook);
    connect(list, &QListWidget::itemActivated, this, openBook);
    connect(&apiClient, &ApiClient::bookCreated, this, &BooksView::refresh);
    refresh();
}

void BooksView::refresh() {
    const int request = ++listRequest;
    apiClient.getBooks(*this, [this, request](const QList<Book> &books) {
        if (request != listRequest) {
            return;
        }
        list->clear();
        emptyLabel->setVisible(books.isEmpty());
        const QDir directory = booksDirectory();
        for (const Book &book : books) {
            auto *item = new QListWidgetItem(QIcon(":/assets/icons/file.png"), book.title, list);
            item->setData(Qt::UserRole, book.id);
            item->setToolTip(book.author.isEmpty() ? book.title : book.title + '\n' + book.author);
            if (!book.coverFilePath.isEmpty()) {
                loadMediaPixmap(*this, directory.filePath(book.coverFilePath), coverSize,
                    [this, request, item](const QPixmap &cover) {
                        if (request == listRequest && !cover.isNull()) {
                            item->setIcon(QIcon(cover));
                        }
                    });
            }
        }
    });
}

void BooksView::importBook(QPushButton &importButton) {
    const QString source = QFileDialog::getOpenFileName(this, "EPUB importieren", {}, "EPUB (*.epub)");
    if (source.isEmpty()) {
        return;
    }
    const QDir directory = booksDirectory();
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString epubPath = directory.filePath(id + ".epub");
    const QString coverPath = directory.filePath(id + ".png");
    importButton.setEnabled(false);
    importButton.setText("EPUB wird importiert …");
    auto *watcher = new QFutureWatcher<EpubImport>(&apiClient);
    connect(watcher, &QFutureWatcher<EpubImport>::finished, &apiClient,
        [watcher, client = &apiClient, button = QPointer(&importButton), id, epubPath, coverPath] {
            const EpubImport result = watcher->result();
            watcher->deleteLater();
            if (button) {
                button->setText("EPUB importieren");
                button->setEnabled(true);
            }
            if (!result.error.isEmpty()) {
                if (button) {
                    QMessageBox::warning(button, "EPUB importieren", result.error);
                } else {
                    emit client->requestFailed(result.error);
                }
                return;
            }
            client->createBook(id, result.title, result.author, result.hasCover, [epubPath, coverPath] {
                (void)QtConcurrent::run(removeEpub, epubPath, coverPath);
            });
        });
    watcher->setFuture(QtConcurrent::run(importEpub, source, epubPath, coverPath));
}

BookReader::BookReader(ApiClient &apiClient, const QString &id, QWidget *parent)
    : QWidget(parent), apiClient(apiClient), bookId(id) {
    auto *layout = new QHBoxLayout(this);
    const int padding = Theme::metric("spaceLg");
    layout->setContentsMargins(padding, padding, padding, padding);

    navigation = new QListView(this);
    navigation->setAccessibleName("Kapitel");
    navigation->setUniformItemSizes(true);
    navigation->setTextElideMode(Qt::ElideRight);
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setFixedWidth(220);
    chapters = new ChapterListModel(navigation);
    navigation->setModel(chapters);
    layout->addWidget(navigation);

    auto *readingLayout = new QVBoxLayout;
    auto *buttons = new QHBoxLayout;
    previousButton = new QPushButton("Vorheriges Kapitel", this);
    nextButton = new QPushButton("Nächstes Kapitel", this);
    previousButton->setEnabled(false);
    nextButton->setEnabled(false);
    buttons->addWidget(previousButton);
    buttons->addWidget(nextButton);
    buttons->addStretch();
    readingLayout->addLayout(buttons);

    status = new QLabel("Buch wird geladen …", this);
    status->setWordWrap(true);
    readingLayout->addWidget(status);

    browser = new QTextBrowser(this);
    browser->setOpenLinks(false);
    browser->setStyleSheet("QTextBrowser { background: #faf8f3; color: #242424; }");
    browser->setAccessibleName("Buchinhalt");
    browser->hide();
    readingLayout->addWidget(browser, 1);
    layout->addLayout(readingLayout, 1);

    connect(navigation->selectionModel(), &QItemSelectionModel::currentChanged, this,
        [this](const QModelIndex &index) {
            if (index.isValid()) {
                selectChapter(index.row());
            }
        });
    connect(previousButton, &QPushButton::clicked, this, [this] {
        navigation->setCurrentIndex(chapters->index(selectedChapter - 1));
    });
    connect(nextButton, &QPushButton::clicked, this, [this] {
        navigation->setCurrentIndex(chapters->index(selectedChapter + 1));
    });
    apiClient.getBook(id, *this, [this](const std::optional<Book> &book) {
        if (book) {
            load(*book);
        } else {
            status->setText("Das Buch konnte nicht geladen werden.");
        }
    });
}

void BookReader::load(const Book &book) {
    epubFile = booksDirectory().filePath(book.epubFilePath);
    savedChapter = book.chapterIndex;
    auto *watcher = new QFutureWatcher<QList<EpubChapter>>(this);
    connect(watcher, &QFutureWatcher<QList<EpubChapter>>::finished, this, [this, watcher] {
        auto index = watcher->result();
        watcher->deleteLater();
        if (index.isEmpty()) {
            status->setText("Die Kapitel der EPUB-Datei konnten nicht geladen werden.");
            return;
        }
        chapters->setChapters(std::move(index));
        const int chapter = std::clamp(savedChapter, 0, chapters->rowCount() - 1);
        navigation->setCurrentIndex(chapters->index(chapter));
    });
    watcher->setFuture(QtConcurrent::run(loadEpubIndex, epubFile));
}

void BookReader::selectChapter(const int index) {
    selectedChapter = index;
    previousButton->setEnabled(index > 0);
    nextButton->setEnabled(index + 1 < chapters->rowCount());

    const bool ready = currentChapter == index;
    browser->setVisible(ready);
    status->setVisible(!ready);
    if (!ready) {
        status->setText("Kapitel wird geladen …");
        loadSelectedChapter();
    }
}

void BookReader::loadSelectedChapter() {
    if (loadingChapter || selectedChapter == currentChapter) {
        return;
    }

    loadingChapter = true;
    const int index = selectedChapter;
    auto *watcher = new QFutureWatcher<std::unique_ptr<QTextDocument>>(this);
    connect(watcher, &QFutureWatcher<std::unique_ptr<QTextDocument>>::finished, this,
        [this, watcher, index] {
            auto document = watcher->future().takeResult();
            watcher->deleteLater();
            loadingChapter = false;
            if (index != selectedChapter) {
                loadSelectedChapter();
                return;
            }
            if (!document) {
                status->setText("Das Kapitel konnte nicht geladen werden.");
                return;
            }

            document->moveToThread(thread());
            document->setParent(browser);
            QPointer<QTextDocument> previous(browser->document());
            browser->setDocument(document.release());
            delete previous.data();
            browser->show();
            browser->document()->setLayoutEnabled(true);
            browser->verticalScrollBar()->setValue(0);
            status->hide();

            currentChapter = index;
            saveChapter();
        });
    watcher->setFuture(QtConcurrent::run(
        loadEpubChapter, epubFile, chapters->chapter(index), browser->font(), Theme::metric("spaceXl")
    ));
}

void BookReader::saveChapter() {
    if (saving || currentChapter < 0 || currentChapter == savedChapter) {
        return;
    }
    saving = true;
    const int index = currentChapter;
    apiClient.updateBookChapter(bookId, index, [reader = QPointer(this), index](const bool success) {
        if (!reader) {
            return;
        }
        if (success) {
            reader->savedChapter = index;
        }
        reader->saving = false;
        if (reader->currentChapter != index) {
            reader->saveChapter();
        }
        if (!reader->saving) {
            const auto continuations = std::exchange(reader->closeContinuations, {});
            for (const auto &continuation : continuations) {
                continuation();
            }
        }
    });
}

void BookReader::saveBeforeClose(std::function<void()> continuation) {
    saveChapter();
    if (saving) {
        closeContinuations.append(std::move(continuation));
    } else {
        continuation();
    }
}
