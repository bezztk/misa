#include "BookViews.h"
#include "resources/Icons.h"

#include "../api/ApiClient.h"
#include "../books/Epub.h"
#include "ListUi.h"
#include "TextCollectionView.h"
#include "MediaImages.h"
#include "Theme.h"

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QHash>
#include <QHelpEvent>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QStackedLayout>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextLayout>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QTreeView>
#include <QUuid>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace {
constexpr QSize coverSize(170, 272);
constexpr QSize bookCardSize(186, 336);
constexpr QSize bookCardGap(12, 12);
constexpr int readingWidth = 800;
constexpr int readingInset = 24;
constexpr int readingFontSize = 18;
constexpr int readingLineHeight = 160;
constexpr int scrollTickInterval = 8;
constexpr double scrollDamping = 22.0; // Per second.
constexpr double maximumScrollSpeed = 3000.0; // Pixels per second.
constexpr double minimumScrollSpeed = 20.0;

struct ReaderChapter {
    std::unique_ptr<QTextDocument> document;
    int textStart = 0;
};

class BookCardDelegate final : public QStyledItemDelegate {
public:
    explicit BookCardDelegate(QObject *parent)
        : QStyledItemDelegate(parent), placeholder(Icons::get(Icons::Book)) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return bookCardSize;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const QRect card(option.rect.topLeft(), bookCardSize);
        const int inset = Theme::metric("spaceSm");
        const QRect coverArea(card.topLeft() + QPoint(inset, inset), coverSize);
        const QPixmap cover = index.data(Qt::DecorationRole).value<QPixmap>();
        painter->save();
        painter->fillRect(card, Theme::color("surfaceRaised"));
        paintListItemState(*painter, card, option);

        if (cover.isNull()) {
            QRect iconArea(QPoint(), Theme::iconSize("tabIconSourceSize"));
            iconArea.moveCenter(coverArea.center());
            placeholder.paint(painter, iconArea);
        } else {
            QRect imageArea(QPoint(), cover.size().scaled(coverSize, Qt::KeepAspectRatio));
            imageArea.moveCenter(coverArea.center());
            imageArea.moveBottom(coverArea.bottom());
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            painter->drawPixmap(imageArea, cover);
        }

        auto title = option;
        title.rect = card.adjusted(inset, coverSize.height() + 2 * inset, -inset, -inset);
        title.font.setPixelSize(Theme::metric("fontBody"));
        title.fontMetrics = QFontMetrics(title.font);
        title.state = QStyle::State_Enabled;
        title.features = QStyleOptionViewItem::HasDisplay | QStyleOptionViewItem::WrapText;
        title.displayAlignment = Qt::AlignHCenter | Qt::AlignTop;
        title.text = index.data(Qt::DisplayRole).toString();
        option.widget->style()->drawControl(QStyle::CE_ItemViewItem, &title, painter, option.widget);
        painter->restore();
    }

private:
    const QIcon placeholder;
};

QDir booksDirectory() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/Books");
}

int formatChapter(QTextDocument &document, const QString &title, const QColor &text) {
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
            format.setForeground(text);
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

const char *textEntryColor(const TextEntryKind kind) {
    switch (kind) {
        case TextEntryKind::Highlight: return "bookHighlight";
        case TextEntryKind::Quote: return "bookQuoteHighlight";
        case TextEntryKind::Poem: return "bookPoemHighlight";
    }
    Q_UNREACHABLE();
}

QToolButton *readerButton(QWidget *parent, const QIcon &icon, const QString &label) {
    auto *button = new QToolButton(parent);
    button->setObjectName("bookReaderButton");
    button->setFixedSize(32, 32);
    button->setIcon(icon);
    button->setIconSize(Theme::iconSize("iconStandard"));
    button->setAutoRaise(true);
    button->setToolTip(label);
    button->setAccessibleName(label);
    return button;
}
}

class BookTextBrowser final : public QTextBrowser {
    Q_OBJECT

public:
    explicit BookTextBrowser(QWidget *parent)
        : QTextBrowser(parent) {
        setObjectName("bookText");
        setFrameShape(QFrame::NoFrame);
        setOpenLinks(false);
        setAccessibleName("Buchinhalt");
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        QFont readingFont(Theme::value("fontFamily"));
        readingFont.setPixelSize(readingFontSize);
        setFont(readingFont);

        scrollTimer.setTimerType(Qt::PreciseTimer);
        scrollTimer.setInterval(scrollTickInterval);
        connect(&scrollTimer, &QTimer::timeout, this, &BookTextBrowser::advanceScroll);
        connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this](const int value) {
            if (!applyingScroll) {
                stopScrolling();
                scrollPosition = value;
            }
        });
        connect(verticalScrollBar(), &QScrollBar::sliderPressed, this, &BookTextBrowser::stopScrolling);
    }

    void resetScroll() {
        stopScrolling();
        setScrollPosition(0.0);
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
        const QPoint pixels = event->pixelDelta();
        const QPoint angle = event->angleDelta();
        const bool pixelInput = !pixels.isNull();
        const int verticalDelta = pixelInput ? pixels.y() : angle.y();
        if (verticalDelta == 0 && (pixels.x() != 0 || angle.x() != 0)) {
            QTextBrowser::wheelEvent(event);
            return;
        }
        const auto *bar = verticalScrollBar();
        if (verticalDelta == 0 || bar->minimum() == bar->maximum()) {
            event->ignore();
            return;
        }

        if (pixelInput) {
            stopScrolling();
            setScrollPosition(scrollPosition - verticalDelta);
        } else {
            const double lineDistance = fontMetrics().lineSpacing() * (readingLineHeight / 100.0);
            const double distance = -verticalDelta / 120.0 * QApplication::wheelScrollLines() * lineDistance;
            if (distance == 0.0) {
                event->ignore();
                return;
            }
            addWheelImpulse(distance);
        }
        event->accept();
    }

private:
    void addWheelImpulse(const double distance) {
        if (scrollVelocity * distance < 0.0) {
            stopScrolling();
        }
        if (scrollTimer.isActive()) {
            integrateScroll();
        } else {
            scrollClock.start();
            lastScrollUpdate = 0;
        }
        scrollVelocity = std::clamp(scrollVelocity + distance * scrollDamping,
                                    -maximumScrollSpeed, maximumScrollSpeed);
        if (atScrollLimit()) {
            stopScrolling();
        } else if (!scrollTimer.isActive()) {
            scrollTimer.start();
        }
    }

    void integrateScroll() {
        const qint64 now = scrollClock.nsecsElapsed();
        const double seconds = (now - lastScrollUpdate) / 1e9;
        lastScrollUpdate = now;
        const double decay = std::exp(-scrollDamping * seconds);
        // Integrate the damped velocity over the actual time between updates.
        pendingDistance += scrollVelocity * (1.0 - decay) / scrollDamping;
        scrollVelocity *= decay;
    }

    void advanceScroll() {
        integrateScroll();
        const bool settled = std::abs(scrollVelocity) < minimumScrollSpeed;
        if (settled) {
            pendingDistance += scrollVelocity / scrollDamping;
        }
        setScrollPosition(scrollPosition + std::exchange(pendingDistance, 0.0));
        if (settled || atScrollLimit()) {
            stopScrolling();
        }
    }

    bool atScrollLimit() const {
        const auto *bar = verticalScrollBar();
        return scrollVelocity < 0.0 ? scrollPosition <= bar->minimum() : scrollPosition >= bar->maximum();
    }

    void setScrollPosition(const double position) {
        auto *bar = verticalScrollBar();
        scrollPosition = std::clamp(position, double(bar->minimum()), double(bar->maximum()));
        const int value = qRound(scrollPosition);
        if (value != bar->value()) {
            const QScopedValueRollback guard(applyingScroll, true);
            bar->setValue(value);
        }
    }

    void stopScrolling() {
        scrollTimer.stop();
        scrollVelocity = 0.0;
        pendingDistance = 0.0;
    }

    QTimer scrollTimer;
    QElapsedTimer scrollClock;
    qint64 lastScrollUpdate = 0;
    double scrollPosition = 0.0;
    double scrollVelocity = 0.0;
    double pendingDistance = 0.0;
    bool applyingScroll = false;
};

class ChapterTreeModel final : public QStandardItemModel {
public:
    static constexpr int chapterRole = Qt::UserRole + 1;
    static constexpr int bookmarkRole = Qt::UserRole + 2;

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
    int bookmarkedChapter() const { return bookmark; }

    QModelIndex chapterIndex(const int row) const {
        return row >= 0 && row < chapterItems.size() ? indexFromItem(chapterItems[row]) : QModelIndex{};
    }

    void highlightChapter(const int row) {
        if (row == highlighted) {
            return;
        }
        if (highlighted >= 0) {
            chapterItems[highlighted]->setData({}, Qt::BackgroundRole);
            chapterItems[highlighted]->setData({}, Qt::ForegroundRole);
        }
        chapterItems[row]->setBackground(Theme::color("stateSelected"));
        chapterItems[row]->setForeground(Theme::color("textPrimary"));
        highlighted = row;
    }

    void setBookmarkedChapter(const int row) {
        if (row == bookmark) {
            return;
        }
        if (const auto old = chapterIndex(bookmark); old.isValid()) {
            setData(old, false, bookmarkRole);
        }
        bookmark = row;
        if (const auto current = chapterIndex(bookmark); current.isValid()) {
            setData(current, true, bookmarkRole);
        }
    }

private:
    QList<EpubChapter> entries;
    QList<QStandardItem *> chapterItems;
    int highlighted = -1;
    int bookmark = -1;
};

namespace {
class ChapterBookmarkDelegate final : public QStyledItemDelegate {
public:
    ChapterBookmarkDelegate(std::function<void(int)> setBookmark, QTreeView *parent)
        : QStyledItemDelegate(parent), setBookmark(std::move(setBookmark)),
          iconSize(Theme::iconSize("iconStandard")), savedIcon(Icons::get(Icons::Bookmark)),
          unsavedIcon(savedIcon.pixmap(iconSize, QIcon::Disabled)) {}

    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override {
        const auto type = event->type();
        if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonRelease
            && type != QEvent::MouseButtonDblClick) {
            return QStyledItemDelegate::editorEvent(event, model, option, index);
        }
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton || !index.data(ChapterTreeModel::chapterRole).isValid()) {
            return false;
        }
        const bool hit = bookmarkRect(option, index).contains(mouse->position().toPoint());
        if (type != QEvent::MouseButtonRelease) {
            pressedBookmark = hit ? index : QModelIndex{};
            return hit;
        }
        const bool pressedHere = pressedBookmark == index;
        pressedBookmark = QModelIndex{};
        if (pressedHere && hit) {
            setBookmark(index.data(ChapterTreeModel::chapterRole).toInt());
        }
        return pressedHere || hit;
    }

    bool helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option,
                   const QModelIndex &index) override {
        if (event->type() == QEvent::ToolTip && index.data(ChapterTreeModel::chapterRole).isValid()
            && bookmarkRect(option, index).contains(event->pos())) {
            QToolTip::showText(event->globalPos(), index.data(ChapterTreeModel::bookmarkRole).toBool()
                ? "Gespeichertes Lesezeichen" : "Lesezeichen setzen", view);
            return true;
        }
        return QStyledItemDelegate::helpEvent(event, view, option, index);
    }

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        if (index.data(ChapterTreeModel::chapterRole).isValid()) {
            option->features |= QStyleOptionViewItem::HasDecoration;
            option->decorationPosition = QStyleOptionViewItem::Right;
            option->decorationSize = iconSize;
            option->icon = index.data(ChapterTreeModel::bookmarkRole).toBool() ? savedIcon : unsavedIcon;
        }
    }

private:
    QRect bookmarkRect(const QStyleOptionViewItem &option, const QModelIndex &index) const {
        auto item = option;
        initStyleOption(&item, index);
        const auto *style = item.widget ? item.widget->style() : QApplication::style();
        return style->subElementRect(QStyle::SE_ItemViewItemDecoration, &item, item.widget)
            .adjusted(-4, -4, 4, 4).intersected(option.rect);
    }

    std::function<void(int)> setBookmark;
    QSize iconSize;
    QIcon savedIcon;
    QIcon unsavedIcon;
    QPersistentModelIndex pressedBookmark;
};
}

BooksView::BooksView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    const int padding = Theme::metric("spaceLg");
    layout->setContentsMargins(padding, padding, padding, padding);

    emptyLabel = new QLabel("Noch keine Bücher importiert.", this);
    emptyLabel->hide();
    layout->addWidget(emptyLabel);
    list = new QListWidget(this);
    list->setAccessibleName("Importierte Bücher");
    list->setViewMode(QListView::IconMode);
    list->setMovement(QListView::Static);
    list->setResizeMode(QListView::Adjust);
    list->setUniformItemSizes(true);
    list->setSelectionMode(QAbstractItemView::NoSelection);
    list->setGridSize(bookCardSize + bookCardGap);
    list->setItemDelegate(new BookCardDelegate(list));
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setMouseTracking(true);
    auto *viewport = list->viewport();
    viewport->setAttribute(Qt::WA_Hover);
    connect(list, &QListWidget::itemEntered, viewport, [viewport] {
        viewport->setCursor(Qt::PointingHandCursor);
    });
    connect(list, &QListWidget::viewportEntered, viewport, &QWidget::unsetCursor);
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
            auto *item = new QListWidgetItem(book.title, list);
            item->setData(Qt::UserRole, book.id);
            item->setToolTip(book.author.isEmpty() ? book.title : book.title + '\n' + book.author);
            if (!book.coverFilePath.isEmpty()) {
                loadMediaPixmap(*this, directory.filePath(book.coverFilePath), coverSize,
                    [this, request, item](const QPixmap &cover) {
                        if (request == listRequest && !cover.isNull()) {
                            item->setData(Qt::DecorationRole, cover);
                        }
                    });
            }
        }
    });
}

void BooksView::importBook(QAction &action) {
    const QString source = QFileDialog::getOpenFileName(this, "EPUB importieren", {}, "EPUB (*.epub)");
    if (source.isEmpty()) {
        return;
    }
    const QDir directory = booksDirectory();
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString epubPath = directory.filePath(id + ".epub");
    const QString coverPath = directory.filePath(id + ".png");
    action.setEnabled(false);
    action.setText("EPUB wird importiert …");
    auto *watcher = new QFutureWatcher<EpubImport>(&apiClient);
    connect(watcher, &QFutureWatcher<EpubImport>::finished, &apiClient,
        [watcher, client = &apiClient, action = QPointer(&action), view = QPointer(this), id, epubPath, coverPath] {
            const EpubImport result = watcher->result();
            watcher->deleteLater();
            if (action) {
                action->setText("EPUB importieren");
                action->setEnabled(true);
            }
            if (!result.error.isEmpty()) {
                if (view) {
                    QMessageBox::warning(view, "EPUB importieren", result.error);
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
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *toolbar = new QWidget(this);
    toolbar->setObjectName("bookReaderToolbar");
    toolbar->setAttribute(Qt::WA_StyledBackground);
    auto *tools = new QHBoxLayout(toolbar);
    tools->setContentsMargins(0, 0, 0, Theme::metric("borderWidth"));
    tools->setSpacing(0);

    auto *sidebarToggle = readerButton(toolbar, Icons::get(Icons::Sidebar), "Kapitelnavigation einklappen");
    sidebarToggle->setCheckable(true);
    sidebarToggle->setChecked(true);
    sidebarToggle->setStyleSheet("border: none;");
    tools->addWidget(sidebarToggle);

    tools->addStretch();

    bookmarkButton = readerButton(toolbar, Icons::get(Icons::Bookmark), "Aktuelles Kapitel als Lesezeichen setzen");
    previousButton = readerButton(toolbar, Icons::get(Icons::LeftArrow), "Vorheriges Kapitel");
    nextButton = readerButton(toolbar, Icons::get(Icons::RightArrow), "Nächstes Kapitel");
    bookmarkButton->setEnabled(false);
    previousButton->setEnabled(false);
    nextButton->setEnabled(false);
    tools->addWidget(bookmarkButton);
    tools->addWidget(previousButton);
    tools->addWidget(nextButton);
    layout->addWidget(toolbar);

    auto *body = new QHBoxLayout;
    body->setSpacing(0);
    layout->addLayout(body, 1);

    navigation = new QTreeView(this);
    navigation->setObjectName("bookChapters");
    navigation->setAccessibleName("Kapitel");
    navigation->setFixedWidth(236);
    navigation->setHeaderHidden(true);
    navigation->setIndentation(16);
    navigation->setUniformRowHeights(true);
    navigation->setTextElideMode(Qt::ElideRight);
    navigation->setMouseTracking(true);
    navigation->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    chapters = new ChapterTreeModel(navigation);
    navigation->setModel(chapters);
    navigation->setItemDelegate(new ChapterBookmarkDelegate([this](const int chapter) {
        setBookmark(chapter);
    }, navigation));
    body->addWidget(navigation);

    connect(sidebarToggle, &QToolButton::toggled, this, [this, sidebarToggle](const bool open) {
        navigation->setVisible(open);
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
    readingPages->setContentsMargins(0, 0, 0, 0);
    status = new QLabel("Buch wird geladen …", readingPane);
    status->setObjectName("bookStatus");
    status->setWordWrap(true);
    status->setAlignment(Qt::AlignCenter);
    readingPages->addWidget(status);

    browser = new BookTextBrowser(readingPane);
    readingPages->addWidget(browser);
    body->addWidget(readingPane, 1);

    connect(browser, &BookTextBrowser::extendContextMenu, this, &BookReader::extendReaderMenu);
    connect(&apiClient, &ApiClient::textEntriesChanged, this, &BookReader::refreshTextEntries);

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
        const bool advanceBookmark = !savingBookmark && currentChapter == selectedChapter
            && currentChapter == chapters->bookmarkedChapter();
        selectChapter(selectedChapter + 1, advanceBookmark);
    });
    connect(bookmarkButton, &QToolButton::clicked, this, [this] {
        setBookmark(currentChapter);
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
    bookAuthor = book.author;
    auto *watcher = new QFutureWatcher<QList<EpubChapter>>(this);
    connect(watcher, &QFutureWatcher<QList<EpubChapter>>::finished, this, [this, watcher, bookmark = book.chapterIndex] {
        auto index = watcher->result();
        watcher->deleteLater();
        if (index.isEmpty()) {
            status->setText("Die Kapitel der EPUB-Datei konnten nicht geladen werden.");
            return;
        }
        const QScopedValueRollback guard(syncingChapterSelection, true);
        chapters->setChapters(std::move(index));
        chapters->setBookmarkedChapter(bookmark);
        const int chapter = pendingTextEntry && *pendingTextEntry->chapterIndex < chapters->chapterCount()
            ? *pendingTextEntry->chapterIndex : std::clamp(bookmark, 0, chapters->chapterCount() - 1);
        selectChapter(chapter);
    });
    watcher->setFuture(QtConcurrent::run(loadEpubIndex, epubFile));
}

void BookReader::openTextEntry(const TextEntry &entry) {
    if (!entry.chapterIndex) {
        return;
    }
    const int chapter = *entry.chapterIndex;
    if (chapters->chapterCount() == 0) {
        pendingTextEntry = entry;
    } else if (chapter < chapters->chapterCount()) {
        pendingTextEntry = entry;
        selectChapter(chapter);
    }
}

void BookReader::selectChapter(const int index, const bool advanceBookmark) {
    if (pendingTextEntry && pendingTextEntry->chapterIndex != index) {
        pendingTextEntry.reset();
    }
    selectedChapter = index;
    advanceBookmarkOnLoad = advanceBookmark;
    syncChapterSelection();
    bookmarkButton->setEnabled(currentChapter == index);
    previousButton->setEnabled(index > 0);
    nextButton->setEnabled(index + 1 < chapters->chapterCount());

    if (currentChapter == index) {
        readingPages->setCurrentWidget(browser);
        revealTextEntry();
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
    chapters->highlightChapter(selectedChapter);
    const QModelIndex row = chapters->chapterIndex(selectedChapter);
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
            const bool advanceBookmark = std::exchange(advanceBookmarkOnLoad, false);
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
            bookmarkButton->setEnabled(true);
            chapterTextStart = chapter.textStart;
            textEntries.clear();
            refreshTextEntries();
            revealTextEntry();
            if (advanceBookmark) {
                setBookmark(index);
            }
        });
    watcher->setFuture(QtConcurrent::run(
        [file = epubFile, chapter = chapters->chapter(index), font = browser->font(),
         text = Theme::color("bookText")] {
            ReaderChapter loaded{loadEpubChapter(file, chapter, font)};
            if (loaded.document) {
                loaded.textStart = formatChapter(*loaded.document, chapter.title, text);
                loaded.document->moveToThread(nullptr);
            }
            return loaded;
        }));
}

void BookReader::refreshTextEntries() {
    if (currentChapter < 0) {
        return;
    }
    const int request = ++textEntriesRequest;
    apiClient.getChapterTextEntries(bookId, currentChapter, *this, [this, request](QList<TextEntry> received) {
        if (request == textEntriesRequest) {
            textEntries = std::move(received);
            renderTextEntries();
        }
    });
}

QTextCursor BookReader::cursorForPosition(const TextPosition &position) const {
    auto *document = browser->document();
    const int chapterLength = document->characterCount() - 1 - chapterTextStart;
    const auto [start, end] = position;
    if (start < 0 || end <= start || end > chapterLength) {
        return {};
    }
    QTextCursor cursor(document);
    cursor.setPosition(chapterTextStart + end);
    cursor.setPosition(chapterTextStart + start, QTextCursor::KeepAnchor);
    return cursor;
}

void BookReader::revealTextEntry() {
    if (!pendingTextEntry) {
        return;
    }
    if (pendingTextEntry->position) {
        const auto cursor = cursorForPosition(*pendingTextEntry->position);
        if (!cursor.isNull()) {
            browser->setTextCursor(cursor);
            browser->ensureCursorVisible();
        }
    }
    pendingTextEntry.reset();
}

void BookReader::renderTextEntries() {
    QList<QTextEdit::ExtraSelection> highlights;
    QList<QTextEdit::ExtraSelection> quotesAndPoems;
    for (const auto &entry : std::as_const(textEntries)) {
        if (!entry.position) {
            continue;
        }
        QTextEdit::ExtraSelection highlight;
        highlight.cursor = cursorForPosition(*entry.position);
        if (!highlight.cursor.isNull()) {
            highlight.format.setBackground(Theme::color(textEntryColor(entry.kind)));
            (entry.kind == TextEntryKind::Highlight ? highlights : quotesAndPoems).append(std::move(highlight));
        }
    }
    highlights.append(quotesAndPoems);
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
    QList<TextEntry> matching;
    const TextEntry *exactMatch = nullptr;
    for (const auto &entry : std::as_const(textEntries)) {
        if (!entry.position) {
            continue;
        }
        const auto [entryStart, entryEnd] = *entry.position;
        const bool inside = entryStart <= clickedOffset && clickedOffset < entryEnd;
        const bool overlaps = start < end && entryStart < endOffset && startOffset < entryEnd;
        if (inside || overlaps) {
            matching.append(entry);
        }
        if (startOffset == entryStart && endOffset == entryEnd) {
            exactMatch = &entry;
        }
    }

    const bool hasText = !text.trimmed().isEmpty();
    if (!hasText && matching.isEmpty()) {
        return;
    }
    menu.addSeparator();
    if (hasText) {
        const TextEntry entry = exactMatch ? *exactMatch : TextEntry{
            .content = std::move(text),
            .author = bookAuthor,
            .bookId = bookId,
            .chapterIndex = currentChapter,
            .position = TextPosition{startOffset, endOffset}
        };
        menu.addAction(exactMatch ? "Texteintrag bearbeiten" : "Text markieren", this, [this, entry] {
            if (const auto edited = showTextEntryDialog(this, apiClient, entry)) {
                apiClient.saveTextEntry(*edited);
                if (entry.chapterIndex == currentChapter) {
                    clearTextSelection();
                }
            }
        });
    }

    QMenu *removalMenu = matching.size() > 1 ? menu.addMenu("Texteintrag löschen") : &menu;
    for (const auto &entry : std::as_const(matching)) {
        QString label = "Texteintrag löschen";
        if (removalMenu != &menu) {
            const QString excerpt = entry.content.simplified();
            label = textEntryKindName(entry.kind) + " · "
                + (excerpt.size() > 48 ? excerpt.left(48) + "…" : excerpt);
        }
        removalMenu->addAction(label, this, [this, id = entry.id] {
            apiClient.deleteTextEntry(id);
            clearTextSelection();
        });
    }
}

void BookReader::clearTextSelection() {
    auto cursor = browser->textCursor();
    if (cursor.hasSelection()) {
        cursor.clearSelection();
        browser->setTextCursor(cursor);
    }
}

void BookReader::setBookmark(const int index) {
    advanceBookmarkOnLoad = false;
    pendingBookmark = index;
    savePendingBookmark();
}

void BookReader::savePendingBookmark() {
    if (savingBookmark || !pendingBookmark) {
        return;
    }
    const int index = *std::exchange(pendingBookmark, std::nullopt);
    if (index == chapters->bookmarkedChapter()) {
        return;
    }
    savingBookmark = true;
    apiClient.updateBookChapter(bookId, index, [reader = QPointer(this), index](const bool success) {
        if (!reader) {
            return;
        }
        if (success) {
            reader->chapters->setBookmarkedChapter(index);
        }
        reader->savingBookmark = false;
        reader->savePendingBookmark();
        if (!reader->savingBookmark) {
            const auto continuations = std::exchange(reader->closeContinuations, {});
            for (const auto &continuation : continuations) {
                continuation();
            }
        }
    });
}

void BookReader::saveBeforeClose(std::function<void()> continuation) {
    if (savingBookmark) {
        closeContinuations.append(std::move(continuation));
    } else {
        continuation();
    }
}

#include "BookViews.moc"
