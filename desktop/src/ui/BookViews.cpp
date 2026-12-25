#include "BookViews.h"
#include "WorkspaceManager.h"
#include "resources/Icons.h"

#include "../ImportDirectory.h"
#include "../api/ApiClient.h"
#include "../books/Epub.h"
#include "CoverCard.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "TextCollectionView.h"
#include "MediaImages.h"
#include "Theme.h"
#include "UiLocale.h"

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QApplication>
#include <QCollator>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHash>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSpinBox>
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
#include <QTreeView>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace {
constexpr int bookAuthorRole = Qt::UserRole + 1;
constexpr int bookProgressRole = Qt::UserRole + 2;
constexpr int bookStatusRole = Qt::UserRole + 3;
constexpr int bookYearRole = Qt::UserRole + 4;
constexpr int bookWordCountRole = Qt::UserRole + 5;
constexpr int bookLastReadRole = Qt::UserRole + 6;
constexpr int maxBookColumns = 6;
constexpr CoverCardLayout bookCardLayout{
    .imageSize = {200, 300}, .textHeight = 93, .twoLineTitle = true, .hoverOutline = true
};

enum class BookStatus { All, Unread, Reading, Read };
enum class BookSort { Title, Author, Added, LastRead, Progress, WordCount };

BookStatus bookStatus(const Book &book) {
    if (book.isRead) {
        return BookStatus::Read;
    }
    const bool started = book.lastReadAt.isValid() || book.chapterIndex > 0 || book.progressWords > 0;
    return started ? BookStatus::Reading : BookStatus::Unread;
}

QString displayBookDate(const QDateTime &date) {
    return date.isValid() ? date.toLocalTime().toString("dd.MM.yyyy HH:mm") : QStringLiteral("–");
}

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

class BookGrid final : public QListWidget {
public:
    using QListWidget::QListWidget;

    QSize sizeHint() const override {
        return {maximumWidth(), QListWidget::sizeHint().height()};
    }
};

class BookCardDelegate final : public QStyledItemDelegate {
public:
    explicit BookCardDelegate(QObject *parent)
        : QStyledItemDelegate(parent), placeholder(Icons::get(Icons::Book)) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return bookCardLayout.size();
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const QPixmap cover = index.data(Qt::DecorationRole).value<QPixmap>();
        const QRect area = coverCardTextArea(option.rect.topLeft(), bookCardLayout);
        QFont font = option.font;
        font.setPixelSize(Theme::metric("fontCaption"));
        const QFontMetrics metrics(font);
        QString caption = index.data(bookAuthorRole).toString();
        const int year = index.data(bookYearRole).toInt();
        if (year > 0) {
            const QString yearText = QString::number(year);
            if (caption.isEmpty()) {
                caption = yearText;
            } else {
                const QString suffix = QStringLiteral(" · ") + yearText;
                caption = metrics.elidedText(caption, Qt::ElideRight, area.width() - metrics.horizontalAdvance(suffix))
                    + suffix;
            }
        }
        paintCoverCard(*painter, option, cover, placeholder,
            index.data(Qt::DisplayRole).toString(), caption, bookCardLayout);

        const auto status = BookStatus(index.data(bookStatusRole).toInt());
        QColor progressColor = Theme::color("statusIdle");
        if (status == BookStatus::Reading) {
            progressColor = Theme::color("statusInProgress");
        } else if (status == BookStatus::Read) {
            progressColor = Theme::color("statusCompleted");
        }
        const int percent = index.data(bookProgressRole).toInt();
        const int y = area.top() + 52 + bookCardLayout.extraTitleHeight();
        painter->save();
        painter->setFont(font);
        painter->setPen(progressColor);
        const QString label = QString("%1 %").arg(percent);
        const int labelWidth = metrics.horizontalAdvance("100 %");
        painter->drawText(QRect(area.right() - labelWidth + 1, y - 5, labelWidth, 16),
            Qt::AlignVCenter | Qt::AlignRight, label);
        const QRect track(area.left(), y, area.width() - labelWidth - 8, 5);
        painter->setPen(Qt::NoPen);
        painter->setBrush(Theme::color("borderControl"));
        painter->drawRoundedRect(track, 2, 2);
        if (percent > 0) {
            QRect fill = track;
            fill.setWidth(qMax(1, track.width() * percent / 100));
            painter->setBrush(progressColor);
            painter->drawRoundedRect(fill, 2, 2);
        }

        const QString words = index.data(bookWordCountRole).toString();
        const QString lastRead = index.data(bookLastReadRole).toString();
        const QRect metadataRow(area.left(), y + 10, area.width(), 16);
        const int dateWidth = metrics.horizontalAdvance(lastRead);
        const int wordsWidth = lastRead.isEmpty() ? metadataRow.width() : metadataRow.width() - dateWidth - 8;
        painter->setPen(Theme::color("textSecondary"));
        if (!words.isEmpty()) {
            painter->drawText(QRect(metadataRow.topLeft(), QSize(wordsWidth, metadataRow.height())), coverCardTextFlags,
                metrics.elidedText(words, Qt::ElideRight, wordsWidth));
        }
        if (!lastRead.isEmpty()) {
            painter->drawText(metadataRow, Qt::AlignVCenter | Qt::AlignRight | Qt::TextSingleLine, lastRead);
        }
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

    void scrollToTextPosition(const int position) {
        QTextCursor cursor(document());
        cursor.setPosition(position);
        setScrollPosition(verticalScrollBar()->value() + cursorRect(cursor).top());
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
            const int scrollLines = QApplication::wheelScrollLines() == 0 ? 0 : 1;
            const double distance = -verticalDelta / 120.0 * scrollLines * lineDistance;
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
            itemFromIndex(old)->setIcon({});
        }
        bookmark = row;
        if (const auto current = chapterIndex(bookmark); current.isValid()) {
            itemFromIndex(current)->setIcon(Icons::get(Icons::BookmarkSelected));
        }
    }

private:
    QList<EpubChapter> entries;
    QList<QStandardItem *> chapterItems;
    int highlighted = -1;
    int bookmark = -1;
};

namespace {
class ChapterNavigation final : public QTreeView {
public:
    ChapterNavigation(std::function<void(int)> setBookmark, QWidget *parent)
        : QTreeView(parent), setBookmark(std::move(setBookmark)) {}

protected:
    bool viewportEvent(QEvent *event) override {
        const auto type = event->type();
        if ((type == QEvent::MouseButtonPress || type == QEvent::MouseButtonRelease
             || type == QEvent::MouseButtonDblClick)
            && static_cast<QMouseEvent *>(event)->button() == Qt::RightButton) {
            event->accept();
            return true;
        }
        return QTreeView::viewportEvent(event);
    }

    void contextMenuEvent(QContextMenuEvent *event) override {
        const bool keyboard = event->reason() == QContextMenuEvent::Keyboard;
        const QModelIndex row = keyboard ? currentIndex() : indexAt(viewport()->mapFromGlobal(event->globalPos()));
        const QVariant chapter = row.data(ChapterTreeModel::chapterRole);
        if (!chapter.isValid()) {
            event->ignore();
            return;
        }
        event->accept();
        QMenu menu(this);
        menu.addAction(Icons::get(Icons::Bookmark), "Lesezeichen setzen", this, [this, index = chapter.toInt()] {
            setBookmark(index);
        });
        menu.exec(keyboard ? viewport()->mapToGlobal(visualRect(row).center()) : event->globalPos());
    }

private:
    std::function<void(int)> setBookmark;
};
}

BooksView::BooksView(ApiClient &apiClient, WorkspaceManager &workspaceManager, QWidget *parent)
    : QWidget(parent), apiClient(apiClient), workspaceManager(workspaceManager) {
    auto *layout = new QVBoxLayout(this);
    const int padding = Theme::metric("spaceLg");
    layout->setContentsMargins(padding, padding, padding, padding);
    layout->setSpacing(0);

    auto *controls = new QHBoxLayout;
    search = addSearchField(*controls, "Nach Titel oder Autor suchen");
    statusFilter = addFilterComboBox(*controls, "Lesestatus");
    statusFilter->addItem("Alle Status", int(BookStatus::All));
    statusFilter->addItem("Ungelesen", int(BookStatus::Unread));
    statusFilter->addItem("In Bearbeitung", int(BookStatus::Reading));
    statusFilter->addItem("Gelesen", int(BookStatus::Read));
    sortOrder = addFilterComboBox(*controls, "Sortierung");
    sortOrder->addItem("Titel", int(BookSort::Title));
    sortOrder->addItem("Autor", int(BookSort::Author));
    sortOrder->addItem("Hinzugefügt am", int(BookSort::Added));
    sortOrder->addItem("Zuletzt gelesen", int(BookSort::LastRead));
    sortOrder->addItem("Lesefortschritt", int(BookSort::Progress));
    sortOrder->addItem("Wortanzahl", int(BookSort::WordCount));
    layout->addLayout(controls);
    layout->addSpacing(Theme::metric("spaceMd"));
    bookCount = new QLabel(this);
    bookCount->setStyleSheet(Theme::style("color: ${textSecondary}; font-size: ${fontCaption}px;"));
    layout->addWidget(bookCount);
    layout->addSpacing(Theme::metric("spaceLg"));

    emptyLabel = new QLabel(this);
    emptyLabel->hide();
    layout->addWidget(emptyLabel);
    list = new BookGrid(this);
    list->setObjectName("coverCardGrid");
    list->setAccessibleName("Importierte Bücher");
    list->setViewMode(QListView::IconMode);
    list->setFlow(QListView::LeftToRight);
    list->setWrapping(true);
    list->setMovement(QListView::Static);
    list->setResizeMode(QListView::Adjust);
    list->setUniformItemSizes(true);
    list->setSelectionMode(QAbstractItemView::NoSelection);
    list->setGridSize(bookCardLayout.gridSize());
    list->setFrameShape(QFrame::NoFrame);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setItemDelegate(new BookCardDelegate(list));
    list->setStyleSheet(Theme::style(Theme::mediaLibrary));
    list->setMouseTracking(true);
    auto *viewport = list->viewport();
    viewport->setAttribute(Qt::WA_Hover);
    connect(list, &QListWidget::itemEntered, viewport, [viewport] {
        viewport->setCursor(Qt::PointingHandCursor);
    });
    connect(list, &QListWidget::viewportEntered, viewport, &QWidget::unsetCursor);
    updateGridWidth();
    layout->addWidget(list, 1, Qt::AlignHCenter);

    const auto openBook = [this](const QListWidgetItem *item) {
        emit bookRequested(item->data(Qt::UserRole).toInt(), item->text());
    };
    connect(list, &QListWidget::itemClicked, this, openBook);
    connect(list, &QListWidget::itemActivated, this, openBook);
    connect(list, &QListWidget::customContextMenuRequested, this, &BooksView::showBookMenu);
    connect(search, &QLineEdit::textChanged, this, &BooksView::renderBooks);
    connect(statusFilter, &QComboBox::currentIndexChanged, this, &BooksView::renderBooks);
    connect(sortOrder, &QComboBox::currentIndexChanged, this, &BooksView::renderBooks);
    connect(&apiClient, &ApiClient::booksChanged, this, &BooksView::refresh);
    refresh();
}

void BooksView::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updateGridWidth();
}

void BooksView::updateGridWidth() {
    const QMargins margins = layout()->contentsMargins();
    const int available = contentsRect().width() - margins.left() - margins.right();
    const int cellWidth = bookCardLayout.gridSize().width();
    const int maxColumns = std::clamp(list->count(), 1, maxBookColumns);
    // Icon mode compares the cell endpoint with the inclusive right edge of the viewport.
    const int columns = std::clamp((available - 1) / cellWidth, 1, maxColumns);
    list->setMaximumWidth(columns * cellWidth + 1);
}

void BooksView::refresh() {
    const int request = ++listRequest;
    apiClient.getBooks(*this, [this, request](QList<Book> received) {
        if (request == listRequest) {
            books = std::move(received);
            renderBooks();
        }
    });
}

void BooksView::renderBooks() {
    const int request = ++renderRequest;
    const QString query = search->text().trimmed();
    const auto filter = BookStatus(statusFilter->currentData().toInt());
    const auto sort = BookSort(sortOrder->currentData().toInt());
    QList<const Book *> visible;
    for (const Book &book : std::as_const(books)) {
        if ((filter == BookStatus::All || bookStatus(book) == filter)
            && (book.title.contains(query, Qt::CaseInsensitive) || book.author.contains(query, Qt::CaseInsensitive))) {
            visible.append(&book);
        }
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::ranges::sort(visible, [&](const Book *first, const Book *second) {
        switch (sort) {
            case BookSort::Title:
                break;
            case BookSort::Author:
                if (const int order = collator.compare(first->author, second->author); order != 0) {
                    return order < 0;
                }
                break;
            case BookSort::Added:
                if (first->addedAt != second->addedAt) return first->addedAt > second->addedAt;
                break;
            case BookSort::LastRead:
                if (first->lastReadAt != second->lastReadAt) return first->lastReadAt > second->lastReadAt;
                break;
            case BookSort::Progress:
                if (first->isRead != second->isRead) return first->isRead;
                if (!first->isRead && first->progress() != second->progress()) return first->progress() > second->progress();
                break;
            case BookSort::WordCount:
                if (first->wordCount != second->wordCount) return first->wordCount > second->wordCount;
                break;
        }
        if (const int order = collator.compare(first->title, second->title); order != 0) {
            return order < 0;
        }
        if (const int order = collator.compare(first->author, second->author); order != 0) {
            return order < 0;
        }
        return first->id < second->id;
    });

    const int scroll = list->verticalScrollBar()->value();
    list->clear();
    const auto &locale = germanUiLocale();
    if (!query.isEmpty() || filter != BookStatus::All) {
        const QString pattern = books.size() == 1 ? "%1 von %2 Buch" : "%1 von %2 Büchern";
        bookCount->setText(pattern.arg(locale.toString(visible.size()), locale.toString(books.size())));
    } else {
        bookCount->setText(books.size() == 1 ? QStringLiteral("1 Buch")
            : QString("%1 Bücher").arg(locale.toString(books.size())));
    }
    emptyLabel->setText(books.isEmpty() ? "Noch keine Bücher importiert." : "Keine passenden Bücher gefunden.");
    emptyLabel->setVisible(visible.isEmpty());
    const QDir directory = booksDirectory();
    for (const Book *book : visible) {
        auto *item = new QListWidgetItem(book->title, list);
        item->setData(Qt::UserRole, book->id);
        item->setData(bookAuthorRole, book->author);
        item->setData(bookProgressRole, book->progressPercent());
        item->setData(bookStatusRole, int(bookStatus(*book)));
        item->setData(bookYearRole, book->publicationYear);
        QString details = QString("%1 % gelesen").arg(book->progressPercent());
        if (book->wordCount >= 0) {
            const QString words = book->wordCount == 1 ? QStringLiteral("1 Wort")
                : QString("%1 Wörter").arg(locale.toString(book->wordCount));
            item->setData(bookWordCountRole, words);
            details += '\n' + words;
        }
        if (book->lastReadAt.isValid()) {
            const QString date = book->lastReadAt.toLocalTime().toString("dd.MM.yyyy");
            item->setData(bookLastReadRole, date);
            details += "\nZuletzt gelesen am " + date;
        }
        item->setToolTip(book->author.isEmpty() ? book->title + '\n' + details
                                              : book->title + '\n' + book->author + '\n' + details);
        item->setData(Qt::AccessibleDescriptionRole, details);
        if (!book->coverFilePath.isEmpty()) {
            loadMediaPixmap(*this, directory.filePath(book->coverFilePath), bookCardLayout.imageSize,
                [this, request, item](const QPixmap &cover) {
                    if (request == renderRequest && !cover.isNull()) {
                        item->setData(Qt::DecorationRole, cover);
                    }
                });
        }
    }
    updateGridWidth();
    layout()->activate();
    list->doItemsLayout();
    list->verticalScrollBar()->setValue(scroll);
}

void BooksView::showBookMenu(const QPoint &position) {
    const auto *item = list->itemAt(position);
    if (!item) {
        return;
    }
    const auto found = std::ranges::find(std::as_const(books), item->data(Qt::UserRole).toInt(), &Book::id);
    if (found == books.cend()) {
        return;
    }
    const Book book = *found;
    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Edit), "Metadaten bearbeiten …", this, [this, book] { editMetadata(book); });
    menu.addAction("Cover ändern …", this, [this, book] { changeCover(book); });
    auto *markRead = menu.addAction("Als gelesen markieren", this, [this, id = book.id] {
        apiClient.markBookRead(id, [view = QPointer(this)](const bool success) {
            if (!success && view) {
                QMessageBox::warning(view, "Buchverwaltung", "Das Buch konnte nicht als gelesen markiert werden.");
            }
        });
    });
    markRead->setEnabled(!book.isRead);
    menu.addSeparator();
    menu.addAction(Icons::get(Icons::Delete), "Buch löschen …", this, [this, book] { deleteBook(book); });
    menu.exec(list->viewport()->mapToGlobal(position));
}

void BooksView::editMetadata(const Book &book) {
    QDialog dialog(this);
    dialog.setWindowTitle("Buchmetadaten bearbeiten");
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);
    auto *title = new QLineEdit(book.title, &dialog);
    auto *author = new QLineEdit(book.author, &dialog);
    auto *description = new QPlainTextEdit(book.description, &dialog);
    auto *language = new QLineEdit(book.language, &dialog);
    auto *year = new QSpinBox(&dialog);
    year->setRange(0, 9999);
    year->setSpecialValueText("–");
    year->setGroupSeparatorShown(false);
    year->setValue(book.publicationYear);
    form->addRow("Titel", title);
    form->addRow("Autor", author);
    form->addRow("Beschreibung", description);
    form->addRow("Sprache", language);
    form->addRow("Erscheinungsjahr", year);
    form->addRow("Wortanzahl", new QLabel(book.wordCount < 0 ? QStringLiteral("–")
        : locale().toString(book.wordCount), &dialog));
    form->addRow("Lesefortschritt", new QLabel(QString("%1 %").arg(book.progressPercent()), &dialog));
    form->addRow("Zuletzt gelesen", new QLabel(displayBookDate(book.lastReadAt), &dialog));
    form->addRow("Hinzugefügt am", new QLabel(displayBookDate(book.addedAt), &dialog));
    auto *error = new QLabel("Die Buchmetadaten konnten nicht gespeichert werden.", &dialog);
    error->hide();
    layout->addWidget(error);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto updateSave = [title, save] { save->setEnabled(!title->text().trimmed().isEmpty()); };
    connect(title, &QLineEdit::textChanged, &dialog, updateSave);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        Book edited = book;
        edited.title = title->text().trimmed();
        edited.author = author->text().trimmed();
        edited.description = description->toPlainText().trimmed();
        edited.language = language->text().trimmed();
        edited.publicationYear = year->value();
        dialog.setEnabled(false);
        error->hide();
        apiClient.saveBookMetadata(edited, [window = QPointer(&dialog), error](const bool success) {
            if (!window) return;
            window->setEnabled(true);
            if (success) {
                window->accept();
            } else {
                error->show();
            }
        });
    });
    layout->addWidget(buttons);
    updateSave();
    prepareFormDialog(dialog, *buttons);
    execDialog(dialog);
}

void BooksView::changeCover(const Book &book) {
    const QString source = showMediaFileDialog(this, "Buchcover auswählen", MediaFileType::Image);
    if (source.isEmpty()) {
        return;
    }
    QImageReader reader(source);
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    const QString directory = QFileInfo(booksDirectory().filePath(book.epubFilePath)).absolutePath();
    QSaveFile cover(QDir(directory).filePath("cover.png"));
    if (image.isNull() || !cover.open(QIODevice::WriteOnly) || !image.save(&cover, "PNG") || !cover.commit()) {
        QMessageBox::warning(this, "Buchcover ändern", "Das Cover konnte nicht gespeichert werden.");
        return;
    }
    if (!book.coverFilePath.isEmpty()) {
        renderBooks();
        return;
    }
    apiClient.registerBookCover(book.id, [view = QPointer(this)](const bool success) {
        if (!success && view) {
            QMessageBox::warning(view, "Buchcover ändern", "Das Cover konnte dem Buch nicht zugeordnet werden.");
        }
    });
}

void BooksView::deleteBook(const Book &book) {
    const auto answer = QMessageBox::question(this, "Buch löschen",
        QString("„%1“ und die zugehörigen EPUB-Dateien löschen? Gespeicherte Auszüge bleiben in der Textsammlung.")
            .arg(book.title), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer != QMessageBox::Yes) {
        return;
    }

    const QString key = QString("books:%1").arg(book.id);
    const QString epub = booksDirectory().filePath(book.epubFilePath);
    const QString cover = QDir(QFileInfo(epub).absolutePath()).filePath("cover.png");
    workspaceManager.prepareView(key, [view = QPointer(this), key, id = book.id, epub, cover] {
        if (!view) return;
        view->apiClient.deleteBook(id,
            [view, workspace = QPointer(&view->workspaceManager), client = &view->apiClient, key, epub, cover]
            (const bool success) {
                if (!success) {
                    if (view) QMessageBox::warning(view, "Buch löschen", "Das Buch konnte nicht gelöscht werden.");
                    return;
                }
                const auto cleanup = [workspace, client, key, epub, cover] {
                    if (workspace) workspace->closeView(key);
                    auto *watcher = new QFutureWatcher<bool>(client);
                    connect(watcher, &QFutureWatcher<bool>::finished, client, [client, watcher] {
                        if (!watcher->result()) {
                            emit client->requestFailed("Die Dateien des gelöschten Buchs konnten nicht vollständig entfernt werden.");
                        }
                        watcher->deleteLater();
                    });
                    watcher->setFuture(QtConcurrent::run(removeEpub, epub, cover));
                };
                if (workspace) {
                    workspace->prepareView(key, cleanup);
                } else {
                    cleanup();
                }
            });
    });
}

void BooksView::importBook(QAction &action) {
    const QString source = showOpenFileDialog(this, "EPUB importieren", {}, "EPUB (*.epub)");
    if (source.isEmpty()) {
        return;
    }
    const QDir directory = booksDirectory();
    const auto directoryId = createImportDirectory(directory);
    if (!directoryId) {
        QMessageBox::warning(this, "EPUB importieren", "Der EPUB-Ordner konnte nicht angelegt werden.");
        return;
    }
    const QDir importDirectory(directory.filePath(QString::number(*directoryId)));
    const QString epubPath = importDirectory.filePath("book.epub");
    const QString coverPath = importDirectory.filePath("cover.png");
    action.setEnabled(false);
    action.setText("EPUB wird importiert …");
    auto *watcher = new QFutureWatcher<EpubImport>(&apiClient);
    connect(watcher, &QFutureWatcher<EpubImport>::finished, &apiClient,
        [watcher, client = &apiClient, action = QPointer(&action), view = QPointer(this),
         directoryId = *directoryId, epubPath, coverPath] {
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
            client->createBook(directoryId, result, [epubPath, coverPath] {
                (void)QtConcurrent::run(removeEpub, epubPath, coverPath);
            });
        });
    watcher->setFuture(QtConcurrent::run(importEpub, source, epubPath, coverPath));
}

BookReader::BookReader(ApiClient &apiClient, const int id, QWidget *parent)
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
    previousButton = readerButton(toolbar, Icons::get(Icons::ChevronLeft), "Vorheriges Kapitel");
    nextButton = readerButton(toolbar, Icons::get(Icons::ChevronRight), "Nächstes Kapitel");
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

    navigation = new ChapterNavigation([this](const int chapter) {
        setBookmark(chapter, wordsBeforeChapter.at(chapter));
    }, this);
    navigation->setObjectName("bookChapters");
    navigation->setAccessibleName("Kapitel");
    navigation->setFixedWidth(236);
    navigation->setHeaderHidden(true);
    navigation->setIndentation(16);
    navigation->setIconSize(Theme::iconSize("iconStandard"));
    navigation->setUniformRowHeights(true);
    navigation->setTextElideMode(Qt::ElideRight);
    navigation->setMouseTracking(true);
    navigation->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    chapters = new ChapterTreeModel(navigation);
    navigation->setModel(chapters);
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
    connect(&apiClient, &ApiClient::bookMetadataChanged, this,
        [this](const int id, const QString &, const QString &author) {
            if (id == bookId) bookAuthor = author;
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
        const bool advanceBookmark = !savingBookmark && currentChapter == selectedChapter
            && currentChapter == chapters->bookmarkedChapter();
        selectChapter(selectedChapter + 1, advanceBookmark);
    });
    connect(bookmarkButton, &QToolButton::clicked, this, [this] {
        const int position = browser->cursorForPosition(QPoint(0, 0)).position() - chapterTextStart;
        const auto firstVisibleWord = std::lower_bound(wordStarts.cbegin(), wordStarts.cend(), position);
        const int start = wordsBeforeChapter.at(currentChapter);
        const int end = wordsBeforeChapter.at(currentChapter + 1);
        setBookmark(currentChapter, qMin(end, start + int(firstVisibleWord - wordStarts.cbegin())));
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
    bookmarkedWords = book.progressWords;
    loadingChapter = true;
    auto *watcher = new QFutureWatcher<QList<EpubChapter>>(this);
    connect(watcher, &QFutureWatcher<QList<EpubChapter>>::finished, this,
        [this, watcher, savedChapter = book.chapterIndex, savedTotal = book.wordCount] {
        auto index = watcher->result();
        watcher->deleteLater();
        loadingChapter = false;
        if (index.isEmpty()) {
            status->setText("Die Kapitel der EPUB-Datei konnten nicht geladen werden.");
            finishClosePreparation();
            return;
        }
        const QScopedValueRollback guard(syncingChapterSelection, true);
        wordsBeforeChapter.reserve(index.size() + 1);
        wordsBeforeChapter.append(0);
        for (const auto &chapter : std::as_const(index)) {
            wordsBeforeChapter.append(wordsBeforeChapter.constLast() + chapter.wordCount);
        }
        const int bookmark = std::clamp(savedChapter, 0, int(index.size()) - 1);
        if (savedTotal != wordsBeforeChapter.constLast()) {
            bookmarkedWords = wordsBeforeChapter.at(bookmark);
        }
        chapters->setChapters(std::move(index));
        chapters->setBookmarkedChapter(bookmark);
        const int chapter = pendingTextEntry && *pendingTextEntry->chapterIndex < chapters->chapterCount()
            ? *pendingTextEntry->chapterIndex : bookmark;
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
    updateBookmarkButton();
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
    if (!WorkspaceManager::isTransferringView(this)) {
        syncChapterSelection();
    }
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
                finishClosePreparation();
                return;
            }
            const bool advanceBookmark = std::exchange(advanceBookmarkOnLoad, false);
            if (!document) {
                status->setText("Das Kapitel konnte nicht geladen werden.");
                finishClosePreparation();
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
            updateBookmarkButton();
            chapterTextStart = chapter.textStart;
            const QString text = browser->document()->toRawText();
            wordStarts = epubWordStarts(QStringView(text).sliced(chapterTextStart));
            if (std::exchange(openingBook, false)) {
                apiClient.recordBookOpened(bookId);
                if (!pendingTextEntry && index == chapters->bookmarkedChapter() && !wordStarts.isEmpty()) {
                    const int word = bookmarkedWords - wordsBeforeChapter.at(index);
                    if (word > 0) {
                        browser->scrollToTextPosition(chapterTextStart + wordStarts.at(qMin(word, int(wordStarts.size()) - 1)));
                    }
                }
            }
            textEntries.clear();
            refreshTextEntries();
            revealTextEntry();
            if (advanceBookmark) {
                setBookmark(index, wordsBeforeChapter.at(index));
            }
            finishClosePreparation();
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

void BookReader::setBookmark(const int index, const int words) {
    advanceBookmarkOnLoad = false;
    pendingBookmark = Bookmark{index, words};
    savePendingBookmark();
}

void BookReader::updateBookmarkButton() {
    const bool chapterVisible = currentChapter >= 0 && currentChapter == selectedChapter;
    const bool bookmarked = chapterVisible && currentChapter == chapters->bookmarkedChapter();
    const QString label = bookmarked
        ? "Lesezeichen auf diese Leseposition setzen" : "Aktuelle Leseposition als Lesezeichen setzen";
    bookmarkButton->setEnabled(chapterVisible);
    bookmarkButton->setCursor(chapterVisible ? Qt::PointingHandCursor : Qt::ArrowCursor);
    bookmarkButton->setIcon(Icons::get(bookmarked ? Icons::BookmarkSelected : Icons::Bookmark));
    bookmarkButton->setToolTip(label);
    bookmarkButton->setAccessibleName(label);
}

void BookReader::savePendingBookmark() {
    if (savingBookmark || !pendingBookmark) {
        return;
    }
    const Bookmark bookmark = *std::exchange(pendingBookmark, std::nullopt);
    if (bookmark == Bookmark{chapters->bookmarkedChapter(), bookmarkedWords}) {
        return;
    }
    savingBookmark = true;
    apiClient.saveBookBookmark(bookId, bookmark.chapter, bookmark.words, wordsBeforeChapter.constLast(),
        [reader = QPointer(this), bookmark](const bool success) {
            if (!reader) {
                return;
            }
            if (success) {
                reader->chapters->setBookmarkedChapter(bookmark.chapter);
                reader->bookmarkedWords = bookmark.words;
                reader->updateBookmarkButton();
            }
            reader->savingBookmark = false;
            reader->savePendingBookmark();
            reader->finishClosePreparation();
        });
}

void BookReader::saveBeforeClose(std::function<void()> continuation) {
    closeContinuations.append(std::move(continuation));
    finishClosePreparation();
}

void BookReader::finishClosePreparation() {
    if (savingBookmark || loadingChapter) {
        return;
    }
    const auto continuations = std::exchange(closeContinuations, {});
    for (const auto &continuation : continuations) {
        continuation();
    }
}

#include "BookViews.moc"
