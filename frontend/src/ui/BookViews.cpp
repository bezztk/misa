#include "BookViews.h"

#include "../api/ApiClient.h"
#include "../books/Epub.h"
#include "LiteraryView.h"
#include "MediaImages.h"
#include "Theme.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QBrush>
#include <QContextMenuEvent>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QHash>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QPointer>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSortFilterProxyModel>
#include <QStackedLayout>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextLayout>
#include <QToolButton>
#include <QTreeView>
#include <QUuid>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrentRun>

#include <algorithm>
#include <memory>
#include <utility>

namespace {
const QSize coverSize(120, 180);
constexpr int readingWidth = 800;
constexpr int readingInset = 24;
constexpr int readingFontSize = 18;
constexpr int readingLineHeight = 160;
constexpr int scrollDuration = 150;

struct ReaderChapter {
    std::unique_ptr<QTextDocument> document;
    int textStart = 0;
};

QDir booksDirectory() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/Books");
}

int formatChapter(QTextDocument &document, const QString &title, const QColor &text, const QColor &heading) {
    document.setDocumentMargin(readingInset);
    auto root = document.rootFrame()->frameFormat();
    root.setTopMargin(48);
    root.setBottomMargin(64);
    root.clearBackground();
    document.rootFrame()->setFrameFormat(root);

    QTextCursor edit(&document);
    edit.beginEditBlock();
    int textStart = 0;
    QTextBlock titleBlock = document.firstBlock();
    while (titleBlock.isValid() && titleBlock.text().trimmed().isEmpty()) {
        titleBlock = titleBlock.next();
    }
    if (!titleBlock.isValid() || (titleBlock.blockFormat().headingLevel() == 0
        && titleBlock.text().simplified().compare(title, Qt::CaseInsensitive) != 0)) {
        const auto originalBlock = edit.blockFormat();
        const auto originalText = edit.charFormat();
        edit.insertText(title, QTextCharFormat());
        edit.insertBlock(originalBlock, originalText);
        textStart = edit.position();
        titleBlock = document.firstBlock();
    }

    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        QTextCursor cursor(block);
        QTextBlockFormat layout = block.blockFormat();
        const bool chapterTitle = block == titleBlock;
        const bool sectionHeading = !chapterTitle && layout.headingLevel() > 0;
        layout.clearBackground();
        if (chapterTitle) {
            layout.setHeadingLevel(1);
            layout.setAlignment(Qt::AlignLeading);
            layout.setIndent(0);
            layout.setLeftMargin(0);
            layout.setRightMargin(0);
            layout.setTextIndent(0);
            layout.clearProperty(QTextFormat::ObjectIndex);
        }
        layout.setLineHeight(chapterTitle || sectionHeading ? 125 : readingLineHeight,
                             QTextBlockFormat::ProportionalHeight);
        layout.setTopMargin(sectionHeading ? 24 : 0);
        layout.setBottomMargin(chapterTitle ? 24 : (cursor.currentTable() ? 0 : block.textList() ? 6 : 14));
        cursor.setBlockFormat(layout);

        QList<QTextLayout::FormatRange> textRuns;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            auto format = fragment.charFormat();
            if (format.isImageFormat()) {
                continue;
            }
            format.clearProperty(QTextFormat::FontPointSize);
            format.clearProperty(QTextFormat::FontSizeAdjustment);
            format.clearBackground();
            format.setProperty(QTextFormat::FontPixelSize, chapterTitle ? 30 : sectionHeading ? 23 : readingFontSize);
            format.setForeground(chapterTitle || sectionHeading ? heading : text);
            if (chapterTitle || sectionHeading) {
                format.setFontWeight(QFont::DemiBold);
            }
            textRuns.append({fragment.position(), fragment.length(), format});
        }
        for (const auto &run : std::as_const(textRuns)) {
            cursor.setPosition(run.start);
            cursor.setPosition(run.start + run.length, QTextCursor::KeepAnchor);
            cursor.setCharFormat(run.format);
        }
    }
    edit.endEditBlock();
    return textStart;
}

const char *annotationColor(const std::optional<LiteraryEntryKind> kind) {
    if (!kind) {
        return "bookHighlight";
    }
    return kind == LiteraryEntryKind::Quote ? "bookQuoteHighlight" : "bookPoemHighlight";
}

QString annotationLabel(const std::optional<LiteraryEntryKind> kind) {
    if (!kind) {
        return "Markierung";
    }
    return kind == LiteraryEntryKind::Quote ? "Zitat" : "Gedicht";
}

QToolButton *readerButton(QWidget *parent, const QString &symbol, const QString &label) {
    auto *button = new QToolButton(parent);
    button->setObjectName("bookReaderButton");
    button->setFixedSize(32, 32);
    button->setText(symbol);
    button->setToolTip(label);
    button->setAccessibleName(label);
    return button;
}
}

class BookTextBrowser final : public QTextBrowser {
    Q_OBJECT
    Q_PROPERTY(qreal scrollProgress READ scrollProgress WRITE advanceScroll)

public:
    explicit BookTextBrowser(QWidget *parent)
        : QTextBrowser(parent), animation(this, "scrollProgress") {
        setObjectName("bookText");
        setFrameShape(QFrame::NoFrame);
        setOpenLinks(false);
        setAccessibleName("Buchinhalt");
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        QFont readingFont(Theme::value("fontFamily"));
        readingFont.setPixelSize(readingFontSize);
        setFont(readingFont);

        animation.setStartValue(0.0);
        animation.setEndValue(1.0);
        animation.setDuration(scrollDuration);
        animation.setLoopCount(-1);
        connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
            if (!applyingScroll) {
                stopScrolling();
            }
        });
        connect(verticalScrollBar(), &QScrollBar::sliderPressed, this, &BookTextBrowser::stopScrolling);
    }

    void resetScroll() {
        stopScrolling();
        verticalScrollBar()->setValue(0);
    }

signals:
    void extendContextMenu(QMenu &menu, int clickedPosition);

protected:
    void contextMenuEvent(QContextMenuEvent *event) override {
        const auto *horizontal = horizontalScrollBar();
        const int x = isRightToLeft() ? horizontal->maximum() - horizontal->value() : horizontal->value();
        const QPoint position = event->pos() + QPoint(x, verticalScrollBar()->value());
        const int clickedPosition = event->reason() == QContextMenuEvent::Keyboard
            ? textCursor().position() : document()->documentLayout()->hitTest(position, Qt::ExactHit);
        std::unique_ptr<QMenu> menu(createStandardContextMenu(position));
        emit extendContextMenu(*menu, clickedPosition);
        menu->exec(event->globalPos());
    }

    void resizeEvent(QResizeEvent *event) override {
        const int available = maximumViewportSize().width()
            + viewportMargins().left() + viewportMargins().right();
        const int inset = qMax(0, (available - readingWidth - 2 * readingInset + 1) / 2);
        if (viewportMargins().left() != inset) {
            setViewportMargins(inset, 0, inset, 0);
        }
        QTextBrowser::resizeEvent(event);
    }

    void wheelEvent(QWheelEvent *event) override {
        auto *bar = verticalScrollBar();
        const QPoint pixels = event->pixelDelta();
        const qreal lineDistance = fontMetrics().lineSpacing() * (readingLineHeight / 100.0);
        const qreal distance = pixels.isNull()
            ? -event->angleDelta().y() / 120.0 * QApplication::wheelScrollLines() * lineDistance
            : -pixels.y();
        if (distance == 0 && (pixels.x() != 0 || event->angleDelta().x() != 0)) {
            QTextBrowser::wheelEvent(event);
            return;
        }
        if (distance == 0 || bar->minimum() == bar->maximum()) {
            event->ignore();
            return;
        }

        if (steps.isEmpty()) {
            clock.start();
            position = bar->value();
        } else if ((distance > 0) != (steps.last().distance > 0)) {
            steps.clear();
            position = bar->value();
        }
        qreal target = position;
        for (const auto &step : std::as_const(steps)) {
            target += step.distance * (1 - step.applied);
        }
        const qreal destination = std::clamp(target + distance, qreal(bar->minimum()), qreal(bar->maximum()));
        if (!qFuzzyCompare(target, destination)) {
            steps.append({clock.elapsed(), destination - target, 0});
            if (animation.state() != QAbstractAnimation::Running) {
                animation.start();
            }
        }
        event->accept();
    }

private:
    struct ScrollStep {
        qint64 started;
        qreal distance;
        qreal applied;
    };

    qreal scrollProgress() const { return progress; }

    void advanceScroll(const qreal frame) {
        progress = frame;
        if (steps.isEmpty()) {
            animation.stop();
            return;
        }
        const qint64 now = clock.elapsed();
        // Each wheel event contributes its own eased movement on the shared animation clock.
        for (auto &step : steps) {
            const qreal elapsed = qMin(1.0, (now - step.started) / qreal(scrollDuration));
            const qreal applied = easing.valueForProgress(elapsed);
            position += step.distance * (applied - step.applied);
            step.applied = applied;
        }
        while (!steps.isEmpty() && steps.first().applied >= 1) {
            steps.removeFirst();
        }

        const QScopedValueRollback guard(applyingScroll, true);
        auto *bar = verticalScrollBar();
        bar->setValue(qRound(std::clamp(position, qreal(bar->minimum()), qreal(bar->maximum()))));
        if (steps.isEmpty()) {
            animation.stop();
        }
    }

    void stopScrolling() {
        steps.clear();
        animation.stop();
    }

    QPropertyAnimation animation;
    QElapsedTimer clock;
    const QEasingCurve easing{QEasingCurve::OutCubic};
    QList<ScrollStep> steps;
    qreal progress = 0;
    qreal position = 0;
    bool applyingScroll = false;
};

class ChapterTreeModel final : public QStandardItemModel {
public:
    static constexpr int chapterRole = Qt::UserRole + 1;

    explicit ChapterTreeModel(QObject *parent) : QStandardItemModel(parent) {}

    void setChapters(QList<EpubChapter> chapters) {
        entries = std::move(chapters);
        chapterItems.reserve(entries.size());
        QHash<int, QStandardItem *> volumes;
        QList<QStandardItem *> roots;
        QFont volumeFont = QApplication::font();
        volumeFont.setWeight(QFont::DemiBold);

        for (int i = 0; i < entries.size(); ++i) {
            const auto &entry = entries[i];
            auto *item = new QStandardItem(entry.title);
            item->setData(i, chapterRole);
            item->setEditable(false);
            item->setToolTip(entry.title);
            chapterItems.append(item);

            if (entry.volumeId < 0) {
                roots.append(item);
                continue;
            }
            auto *&volume = volumes[entry.volumeId];
            if (!volume) {
                volume = new QStandardItem(entry.volumeTitle);
                volume->setFlags(Qt::ItemIsEnabled);
                volume->setFont(volumeFont);
                volume->setToolTip(entry.volumeTitle);
                roots.append(volume);
            }
            volume->appendRow(item);
        }
        invisibleRootItem()->appendRows(roots);
    }

    int chapterCount() const { return static_cast<int>(entries.size()); }
    const EpubChapter &chapter(const int row) const { return entries[row]; }

    QModelIndex chapterIndex(const int row) const {
        return row >= 0 && row < chapterItems.size() ? indexFromItem(chapterItems[row]) : QModelIndex{};
    }

    void highlightChapter(const int row) {
        if (row == highlighted) {
            return;
        }
        if (highlighted >= 0) {
            chapterItems[highlighted]->setBackground(QBrush());
            chapterItems[highlighted]->setForeground(QBrush());
        }
        chapterItems[row]->setBackground(Theme::color("stateSelected"));
        chapterItems[row]->setForeground(Theme::color("textPrimary"));
        highlighted = row;
    }

private:
    QList<EpubChapter> entries;
    QList<QStandardItem *> chapterItems;
    int highlighted = -1;
};

class ChapterSearchModel final : public QSortFilterProxyModel {
public:
    explicit ChapterSearchModel(QObject *parent) : QSortFilterProxyModel(parent) {
        setFilterCaseSensitivity(Qt::CaseInsensitive);
        setRecursiveFilteringEnabled(true);
        setAutoAcceptChildRows(true);
    }

    void setCurrentChapter(const int chapter) {
        if (chapter == currentChapter) {
            return;
        }
        const bool searchActive = !filterRegularExpression().pattern().isEmpty();
        if (searchActive) {
            beginFilterChange();
        }
        currentChapter = chapter;
        if (searchActive) {
            endFilterChange(Direction::Rows);
        }
    }

protected:
    bool filterAcceptsRow(const int row, const QModelIndex &parent) const override {
        if (filterRegularExpression().pattern().isEmpty()) {
            return true;
        }
        const auto chapter = sourceModel()->index(row, 0, parent).data(ChapterTreeModel::chapterRole);
        return (chapter.isValid() && chapter.toInt() == currentChapter)
            || QSortFilterProxyModel::filterAcceptsRow(row, parent);
    }

private:
    int currentChapter = -1;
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
    setStyleSheet(Theme::style(Theme::bookReader));
    auto *layout = new QVBoxLayout(this);
    const int padding = Theme::metric("spaceLg");
    const int spacing = Theme::metric("spaceSm");
    layout->setContentsMargins(padding, padding, padding, padding);
    layout->setSpacing(spacing);

    auto *toolbar = new QWidget(this);
    toolbar->setObjectName("bookReaderToolbar");
    toolbar->setAttribute(Qt::WA_StyledBackground);
    auto *tools = new QHBoxLayout(toolbar);
    tools->setContentsMargins(spacing, Theme::metric("spaceXs"), spacing, Theme::metric("spaceXs"));
    tools->setSpacing(spacing);

    auto *sidebarToggle = readerButton(toolbar, "☰", "Kapitelnavigation einklappen");
    sidebarToggle->setCheckable(true);
    sidebarToggle->setChecked(true);
    tools->addWidget(sidebarToggle);

    auto *search = new QLineEdit(toolbar);
    search->setObjectName("bookChapterSearch");
    search->setAccessibleName("Kapitel suchen");
    search->setPlaceholderText("Kapitel suchen …");
    search->setClearButtonEnabled(true);
    search->setMaximumWidth(320);
    tools->addWidget(search, 1);
    tools->addStretch();

    previousButton = readerButton(toolbar, "‹", "Vorheriges Kapitel");
    nextButton = readerButton(toolbar, "›", "Nächstes Kapitel");
    previousButton->setEnabled(false);
    nextButton->setEnabled(false);
    tools->addWidget(previousButton);
    tools->addWidget(nextButton);
    layout->addWidget(toolbar);

    auto *body = new QHBoxLayout;
    body->setSpacing(spacing);
    layout->addLayout(body, 1);

    auto *sidebar = new QWidget(this);
    sidebar->setObjectName("bookChapterSidebar");
    sidebar->setAttribute(Qt::WA_StyledBackground);
    sidebar->setFixedWidth(236);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(spacing, spacing, spacing, spacing);
    navigation = new QTreeView(sidebar);
    navigation->setObjectName("bookChapters");
    navigation->setAccessibleName("Kapitel");
    navigation->setHeaderHidden(true);
    navigation->setIndentation(16);
    navigation->setUniformRowHeights(true);
    navigation->setTextElideMode(Qt::ElideRight);
    navigation->setMouseTracking(true);
    navigation->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    chapters = new ChapterTreeModel(navigation);
    chapterFilter = new ChapterSearchModel(navigation);
    chapterFilter->setSourceModel(chapters);
    navigation->setModel(chapterFilter);
    sidebarLayout->addWidget(navigation);
    body->addWidget(sidebar);

    connect(sidebarToggle, &QToolButton::toggled, this, [this, sidebar, sidebarToggle](const bool open) {
        sidebar->setVisible(open);
        const QString label = open ? "Kapitelnavigation einklappen" : "Kapitelnavigation ausklappen";
        sidebarToggle->setToolTip(label);
        sidebarToggle->setAccessibleName(label);
        if (open) {
            syncChapterSelection();
        }
    });

    auto *readingPane = new QWidget(this);
    readingPane->setObjectName("bookReadingPane");
    readingPane->setAttribute(Qt::WA_StyledBackground);
    readingPages = new QStackedLayout(readingPane);
    status = new QLabel("Buch wird geladen …", readingPane);
    status->setObjectName("bookStatus");
    status->setWordWrap(true);
    status->setAlignment(Qt::AlignCenter);
    readingPages->addWidget(status);

    browser = new BookTextBrowser(readingPane);
    readingPages->addWidget(browser);
    body->addWidget(readingPane, 1);

    connect(browser, &BookTextBrowser::extendContextMenu, this, &BookReader::extendReaderMenu);
    connect(&apiClient, &ApiClient::bookAnnotationsChanged, this, [this](const QString &id, const int chapter) {
        if (id == bookId && chapter == currentChapter) {
            refreshAnnotations();
        }
    });
    connect(&apiClient, &ApiClient::literaryEntryDeleted, this, &BookReader::refreshAnnotations);

    search->setEnabled(false);
    connect(chapters, &QAbstractItemModel::rowsInserted, search, [search] { search->setEnabled(true); });
    connect(search, &QLineEdit::textChanged, this, [this, sidebarToggle](const QString &query) {
        const QScopedValueRollback guard(syncingChapterSelection, true);
        const QString term = query.trimmed();
        chapterFilter->setFilterFixedString(term);
        if (term.isEmpty()) {
            navigation->collapseAll();
        } else {
            sidebarToggle->setChecked(true);
            for (int row = 0; row < chapterFilter->rowCount(); ++row) {
                const QModelIndex root = chapterFilter->index(row, 0);
                if (chapterFilter->hasChildren(root)) {
                    navigation->expand(root);
                }
            }
        }
        syncChapterSelection();
    });
    connect(navigation->selectionModel(), &QItemSelectionModel::currentChanged, this,
        [this](const QModelIndex &index) {
            if (!syncingChapterSelection && index.isValid()) {
                const QVariant chapter = index.data(ChapterTreeModel::chapterRole);
                if (chapter.isValid()) {
                    selectChapter(chapter.toInt());
                }
            }
        });
    connect(previousButton, &QToolButton::clicked, this, [this] {
        selectChapter(selectedChapter - 1);
    });
    connect(nextButton, &QToolButton::clicked, this, [this] {
        selectChapter(selectedChapter + 1);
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
        const QScopedValueRollback guard(syncingChapterSelection, true);
        chapters->setChapters(std::move(index));
        const int chapter = std::clamp(savedChapter, 0, chapters->chapterCount() - 1);
        selectChapter(chapter);
    });
    watcher->setFuture(QtConcurrent::run(loadEpubIndex, epubFile));
}

void BookReader::selectChapter(const int index) {
    selectedChapter = index;
    syncChapterSelection();
    previousButton->setEnabled(index > 0);
    nextButton->setEnabled(index + 1 < chapters->chapterCount());

    if (currentChapter == index) {
        readingPages->setCurrentWidget(browser);
    } else {
        status->setText("Kapitel wird geladen …");
        readingPages->setCurrentWidget(status);
        loadSelectedChapter();
    }
}

void BookReader::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    syncChapterSelection();
}

void BookReader::syncChapterSelection() {
    if (selectedChapter < 0) {
        return;
    }
    const QScopedValueRollback guard(syncingChapterSelection, true);
    chapterFilter->setCurrentChapter(selectedChapter);
    chapters->highlightChapter(selectedChapter);
    const QModelIndex row = chapterFilter->mapFromSource(chapters->chapterIndex(selectedChapter));
    if (row.parent().isValid()) {
        navigation->expand(row.parent());
    }
    navigation->selectionModel()->setCurrentIndex(row, QItemSelectionModel::ClearAndSelect);
    if (row.isValid() && navigation->isVisible()) {
        navigation->scrollTo(row);
    }
}

void BookReader::loadSelectedChapter() {
    if (loadingChapter || selectedChapter == currentChapter) {
        return;
    }

    loadingChapter = true;
    const int index = selectedChapter;
    auto *watcher = new QFutureWatcher<ReaderChapter>(this);
    connect(watcher, &QFutureWatcher<ReaderChapter>::finished, this,
        [this, watcher, index] {
            auto chapter = watcher->future().takeResult();
            auto &document = chapter.document;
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
            browser->setExtraSelections({});
            QPointer<QTextDocument> previous(browser->document());
            browser->setDocument(document.release());
            delete previous.data();
            readingPages->setCurrentWidget(browser);
            browser->document()->setLayoutEnabled(true);
            browser->resetScroll();

            currentChapter = index;
            chapterTextStart = chapter.textStart;
            annotations.clear();
            refreshAnnotations();
            saveChapter();
        });
    watcher->setFuture(QtConcurrent::run(
        [file = epubFile, chapter = chapters->chapter(index), font = browser->font(),
         text = Theme::color("bookText"), heading = Theme::color("bookHeading")] {
            ReaderChapter loaded{loadEpubChapter(file, chapter, font)};
            if (loaded.document) {
                loaded.textStart = formatChapter(*loaded.document, chapter.title, text, heading);
                loaded.document->moveToThread(nullptr);
            }
            return loaded;
        }));
}

void BookReader::refreshAnnotations() {
    if (currentChapter < 0) {
        return;
    }
    const int request = ++annotationRequest;
    apiClient.getBookAnnotations(bookId, currentChapter, *this, [this, request](QList<BookAnnotation> received) {
        if (request == annotationRequest) {
            annotations = std::move(received);
            renderAnnotations();
        }
    });
}

void BookReader::renderAnnotations() {
    auto *document = browser->document();
    const int chapterLength = document->characterCount() - 1 - chapterTextStart;
    QList<QTextEdit::ExtraSelection> highlights;
    QList<QTextEdit::ExtraSelection> literaryHighlights;
    for (const auto &annotation : std::as_const(annotations)) {
        if (annotation.startOffset < 0 || annotation.endOffset <= annotation.startOffset
            || annotation.endOffset > chapterLength) {
            continue;
        }
        QTextEdit::ExtraSelection highlight;
        highlight.cursor = QTextCursor(document);
        highlight.cursor.setPosition(chapterTextStart + annotation.startOffset);
        highlight.cursor.setPosition(chapterTextStart + annotation.endOffset, QTextCursor::KeepAnchor);
        highlight.format.setBackground(Theme::color(annotationColor(annotation.literaryKind)));
        (annotation.literaryKind ? literaryHighlights : highlights).append(std::move(highlight));
    }
    highlights.append(literaryHighlights);
    browser->setExtraSelections(highlights);
}

void BookReader::extendReaderMenu(QMenu &menu, const int clickedPosition) {
    if (currentChapter < 0) {
        return;
    }
    QTextCursor selection = browser->textCursor();
    const int start = std::max(chapterTextStart, selection.selectionStart());
    const int end = selection.selectionEnd();
    QString text;
    if (start < end) {
        selection.setPosition(start);
        selection.setPosition(end, QTextCursor::KeepAnchor);
        text = selection.selectedText();
        text.replace(QChar::ParagraphSeparator, u'\n');
        text.replace(QChar::LineSeparator, u'\n');
        text.remove(QChar::ObjectReplacementCharacter);
    }

    const int startOffset = start - chapterTextStart;
    const int endOffset = end - chapterTextStart;
    const int clickedOffset = clickedPosition - chapterTextStart;
    QList<BookAnnotation> matching;
    for (const auto &annotation : std::as_const(annotations)) {
        const bool inside = annotation.startOffset <= clickedOffset && clickedOffset < annotation.endOffset;
        const bool overlaps = start < end && annotation.startOffset < endOffset && startOffset < annotation.endOffset;
        if (inside || overlaps) {
            matching.append(annotation);
        }
    }

    const bool hasText = !text.trimmed().isEmpty();
    if (!hasText && matching.isEmpty()) {
        return;
    }
    menu.addSeparator();
    if (hasText) {
        const BookAnnotation annotation{
            .bookId = bookId,
            .chapterIndex = currentChapter,
            .startOffset = startOffset,
            .endOffset = endOffset,
            .selectedText = std::move(text)
        };
        menu.addAction("Text markieren", this, [this, annotation] { saveAnnotation(annotation); });
        menu.addAction("Als Zitat speichern", this, [this, annotation] {
            saveAnnotation(annotation, LiteraryEntryKind::Quote);
        });
        menu.addAction("Als Gedicht speichern", this, [this, annotation] {
            saveAnnotation(annotation, LiteraryEntryKind::Poem);
        });
    }

    QMenu *removalMenu = matching.size() > 1 ? menu.addMenu("Markierung entfernen") : &menu;
    for (const auto &annotation : std::as_const(matching)) {
        QString label = "Markierung entfernen";
        if (removalMenu != &menu) {
            const QString excerpt = annotation.selectedText.simplified();
            label = annotationLabel(annotation.literaryKind) + " · "
                + (excerpt.size() > 48 ? excerpt.left(48) + "…" : excerpt);
        }
        removalMenu->addAction(label, this, [this, annotation] {
            apiClient.deleteBookAnnotation(annotation);
            clearTextSelection();
        });
    }
}

void BookReader::saveAnnotation(const BookAnnotation &annotation, const std::optional<LiteraryEntryKind> kind) {
    std::optional<LiteraryEntry> entry;
    if (kind) {
        entry = showLiteraryEntryDialog(this, apiClient, {.kind = *kind, .content = annotation.selectedText});
        if (!entry) {
            return;
        }
    }
    apiClient.createBookAnnotation(annotation, entry);
    if (annotation.chapterIndex == currentChapter) {
        clearTextSelection();
    }
}

void BookReader::clearTextSelection() {
    auto cursor = browser->textCursor();
    if (cursor.hasSelection()) {
        cursor.clearSelection();
        browser->setTextCursor(cursor);
    }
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

#include "BookViews.moc"
