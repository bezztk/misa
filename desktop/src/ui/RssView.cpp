#include "RssView.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "NavigationListDelegate.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHash>
#include <QHelpEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextDocumentFragment>
#include <QTextLayout>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <functional>
#include <optional>

namespace {

constexpr int allFeedsId = 0;
constexpr int feedIdRole = Qt::UserRole;
enum ArticleRole { EntryIdRole = Qt::UserRole, GroupRole, SourceRole, TimeRole, UrlRole, ReadRole, SummaryRole, BookmarkRole };
enum class ArticleFilter { All, Unread, Bookmarked };
enum class ArticleAction { Open, Read, Bookmark };
constexpr std::array articleActions{ArticleAction::Open, ArticleAction::Read, ArticleAction::Bookmark};

constexpr int articleInset = 22;
constexpr int articlePadding = 10;
constexpr int actionSize = 24;

QString displayedTitle(const QString &title) {
    const QUrl url(title);
    return (url.scheme() == "https" || url.scheme() == "http") && !url.host().isEmpty()
        ? url.host() : title;
}

QString articleSummary(const QString &html) {
    static const QRegularExpression url(R"(\bhttps?://[^\s<>]+)", QRegularExpression::CaseInsensitiveOption);
    return QTextDocumentFragment::fromHtml(html).toPlainText().remove(url).simplified();
}

QRect articleActionRect(const QRect &bounds, const ArticleAction action) {
    const int offset = (static_cast<int>(action) + 1) * actionSize;
    return {bounds.right() + 1 - articleInset - offset, bounds.top() + 6, actionSize, actionSize};
}

std::optional<ArticleAction> articleActionAt(const QRect &bounds, const QPoint &point) {
    for (const ArticleAction action : articleActions) {
        if (articleActionRect(bounds, action).contains(point)) {
            return action;
        }
    }
    return std::nullopt;
}

void openArticle(const QString &url) {
    if (!url.isEmpty()) {
        QDesktopServices::openUrl(QUrl(url));
    }
}

class ArticleList final : public QListWidget {
public:
    ArticleList(ApiClient &apiClient, QWidget *parent) : QListWidget(parent), apiClient(apiClient) {}

protected:
    void mousePressEvent(QMouseEvent *event) override {
        if (!captureActionPress(*event)) {
            QListWidget::mousePressEvent(event);
        }
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if (captureActionPress(*event)) {
            pressedItem = QModelIndex{};
        } else {
            QListWidget::mouseDoubleClickEvent(event);
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() != Qt::LeftButton || !pressedAction) {
            QListWidget::mouseReleaseEvent(event);
            return;
        }

        const auto action = *pressedAction;
        const auto point = event->position().toPoint();
        const QModelIndex index = indexAt(point);
        const bool activatesAction = index.isValid() && index == pressedItem
            && articleActionRect(visualRect(index), action).contains(point);
        pressedAction.reset();
        pressedItem = QModelIndex{};
        event->accept();
        if (!activatesAction) {
            return;
        }

        const int id = index.data(EntryIdRole).toInt();
        switch (action) {
            case ArticleAction::Open: openArticle(index.data(UrlRole).toString()); break;
            case ArticleAction::Read: apiClient.updateRssEntryRead(id, !index.data(ReadRole).toBool()); break;
            case ArticleAction::Bookmark:
                apiClient.updateRssEntryBookmark(id, !index.data(BookmarkRole).toBool());
                break;
        }
    }

private:
    bool captureActionPress(QMouseEvent &event) {
        if (event.button() != Qt::LeftButton) {
            return false;
        }
        const auto point = event.position().toPoint();
        const QModelIndex index = indexAt(point);
        pressedAction = index.data(EntryIdRole).isValid()
            ? articleActionAt(visualRect(index), point) : std::nullopt;
        pressedItem = pressedAction ? index : QModelIndex{};
        if (pressedAction) {
            event.accept();
        }
        return pressedAction.has_value();
    }

    ApiClient &apiClient;
    QPersistentModelIndex pressedItem;
    std::optional<ArticleAction> pressedAction;
};

QStringList wrappedLines(const QString &text, const QFont &font, const int width, const int maxLines) {
    QStringList lines;
    if (text.isEmpty()) {
        return lines;
    }

    const int lineWidth = std::max(1, width);
    QTextLayout layout(text, font);
    QTextOption options;
    options.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(options);
    layout.beginLayout();
    for (int i = 0; i < maxLines; ++i) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(lineWidth);
        const int start = line.textStart();
        if (i + 1 == maxLines && start + line.textLength() < text.size()) {
            lines.append(QFontMetrics(font).elidedText(text.mid(start), Qt::ElideRight, lineWidth));
        } else {
            lines.append(text.mid(start, line.textLength()).trimmed());
        }
    }
    layout.endLayout();
    return lines;
}

struct ArticleText {
    ArticleText(const QFont &font, const QModelIndex &index, const int width)
        : titleFont(font), metadataFont(font), summaryFont(font) {
        titleFont.setPixelSize(Theme::metric("fontTitle"));
        titleFont.setWeight(index.data(ReadRole).toBool() ? Theme::fontWeight("fontWeightNormal") : QFont::Bold);
        metadataFont.setPixelSize(Theme::metric("fontCaption"));
        summaryFont.setPixelSize(Theme::metric("fontBody"));

        const int actionWidth = static_cast<int>(articleActions.size()) * actionSize;
        title = wrappedLines(index.data().toString(), titleFont, width - 2 * articleInset - actionWidth - 8, 2);
        summary = wrappedLines(index.data(SummaryRole).toString(), summaryFont, width - 2 * articleInset, 4);
        titleHeight = QFontMetrics(titleFont).lineSpacing() * std::max(1, static_cast<int>(title.size()));
        metadataHeight = QFontMetrics(metadataFont).height();
        summaryHeight = QFontMetrics(summaryFont).lineSpacing() * static_cast<int>(summary.size());
    }

    int height() const {
        return 2 * articlePadding + titleHeight + 4 + metadataHeight + (summaryHeight ? summaryGap + summaryHeight : 0);
    }

    QFont titleFont;
    QFont metadataFont;
    QFont summaryFont;
    QStringList title;
    QStringList summary;
    int titleHeight;
    int metadataHeight;
    int summaryHeight;
    const int summaryGap = Theme::metric("spaceMd");
};

class ArticleDelegate final : public QStyledItemDelegate {
public:
    explicit ArticleDelegate(QListWidget &list) : QStyledItemDelegate(&list), list(list) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        if (!index.data(EntryIdRole).isValid()) {
            return QStyledItemDelegate::sizeHint(option, index);
        }
        return {0, ArticleText(option.font, index, list.viewport()->width()).height()};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        if (!index.data(EntryIdRole).isValid()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        const QRect bounds = option.rect;
        const ArticleText text(option.font, index, bounds.width());
        const bool read = index.data(ReadRole).toBool();
        const bool bookmarked = index.data(BookmarkRole).toBool();
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        const QColor foreground = option.palette.text().color();

        painter->save();
        painter->setClipRect(bounds);
        if (!read || text.summaryHeight) {
            painter->fillRect(bounds, Theme::color("surfaceRaised"));
        }
        paintListItemState(*painter, bounds, option);

        const int left = bounds.left() + articleInset;
        const int width = bounds.width() - 2 * articleInset;
        const int top = bounds.top() + articlePadding;
        painter->setPen(read ? Theme::color("textSecondary") : foreground);
        if (width > 0) {
            drawLines(*painter, text.titleFont, text.title, left, top, width);

            const int metadataTop = top + text.titleHeight + 4;
            const QString time = index.data(TimeRole).toString();
            const QFontMetrics metadataMetrics(text.metadataFont);
            const int timeWidth = metadataMetrics.horizontalAdvance(time);
            const int sourceWidth = std::max(0, width - timeWidth - 12);
            painter->setFont(text.metadataFont);
            painter->setPen(Theme::color("textSecondary"));
            painter->drawText(QRect(left, metadataTop, sourceWidth, text.metadataHeight),
                              Qt::AlignVCenter | Qt::TextSingleLine,
                              metadataMetrics.elidedText(index.data(SourceRole).toString(), Qt::ElideRight, sourceWidth));
            painter->drawText(QRect(left, metadataTop, width, text.metadataHeight),
                              Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, time);

            if (text.summaryHeight) {
                painter->setPen(foreground);
                drawLines(*painter, text.summaryFont, text.summary,
                          left, metadataTop + text.metadataHeight + text.summaryGap, width);
            }
        }

        if (hovered || bookmarked) {
            const auto &icon = bookmarked ? bookmarkSelectedIcon : bookmarkIcon;
            icon.paint(painter, articleActionRect(bounds, ArticleAction::Bookmark).adjusted(4, 4, -4, -4));
        }
        if (hovered) {
            drawEye(*painter, articleActionRect(bounds, ArticleAction::Read), read);
            openIcon.paint(painter, articleActionRect(bounds, ArticleAction::Open).adjusted(5, 5, -5, -5),
                           Qt::AlignCenter, index.data(UrlRole).toString().isEmpty() ? QIcon::Disabled : QIcon::Normal);
        }

        painter->setPen(Theme::color("textCollectionDivider"));
        painter->drawLine(bounds.bottomLeft(), bounds.bottomRight());
        if (!read) {
            painter->fillRect(bounds.left(), bounds.top(), 2, bounds.height(), Theme::color("accent"));
        }
        painter->restore();
    }

    bool helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option,
                   const QModelIndex &index) override {
        if (event->type() != QEvent::ToolTip || !index.data(EntryIdRole).isValid()) {
            return QStyledItemDelegate::helpEvent(event, view, option, index);
        }
        const auto action = articleActionAt(option.rect, event->pos());
        if (!action) {
            return QStyledItemDelegate::helpEvent(event, view, option, index);
        }
        QString label;
        switch (*action) {
            case ArticleAction::Open: label = "Beitrag im Browser öffnen"; break;
            case ArticleAction::Read:
                label = index.data(ReadRole).toBool() ? "Als ungelesen markieren" : "Als gelesen markieren";
                break;
            case ArticleAction::Bookmark:
                label = index.data(BookmarkRole).toBool() ? "Lesezeichen entfernen" : "Für später speichern";
                break;
        }
        QToolTip::showText(event->globalPos(), label, view->viewport(), articleActionRect(option.rect, *action));
        return true;
    }

private:
    static void drawLines(QPainter &painter, const QFont &font, const QStringList &lines,
                          const int x, int y, const int width) {
        painter.setFont(font);
        const int lineHeight = QFontMetrics(font).lineSpacing();
        for (const QString &line : lines) {
            painter.drawText(QRect(x, y, width, lineHeight), Qt::AlignVCenter | Qt::TextSingleLine, line);
            y += lineHeight;
        }
    }

    static void drawEye(QPainter &painter, const QRect &bounds, const bool crossedOut) {
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(bounds.center());
        painter.setPen(QPen(Theme::color("textSecondary"), 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);

        QPainterPath eye;
        eye.moveTo(-7, 0);
        eye.cubicTo(-3, -6, 3, -6, 7, 0);
        eye.cubicTo(3, 6, -3, 6, -7, 0);
        painter.drawPath(eye);
        painter.drawEllipse(QPointF(0, 0), 2, 2);
        if (crossedOut) {
            painter.drawLine(QPointF(-6, -5), QPointF(6, 5));
        }
        painter.restore();
    }

    QListWidget &list;
    const QIcon openIcon = Icons::get(Icons::Open);
    const QIcon bookmarkIcon = Icons::get(Icons::Bookmark);
    const QIcon bookmarkSelectedIcon = Icons::get(Icons::BookmarkSelected, Theme::color("accent"));
};

class DateHeader final : public QWidget {
public:
    DateHeader(
        const QString &text,
        const bool collapsed,
        std::function<void(bool)> toggled,
        QWidget *parent
    ) : QWidget(parent), collapsed(collapsed), toggled(std::move(toggled)) {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(15, 8, articleInset, 4);
        layout->setSpacing(Theme::metric("spaceSm"));
        button = new QToolButton(this);
        button->setArrowType(collapsed ? Qt::RightArrow : Qt::DownArrow);
        button->setAutoRaise(true);
        button->setAccessibleName(text);
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedSize(16, 16);
        button->setStyleSheet(Theme::style(Theme::flatToolButton));
        layout->addWidget(button);
        auto *label = new QLabel(text, this);
        QFont font = label->font();
        font.setBold(true);
        label->setFont(font);
        layout->addWidget(label);
        auto *separator = new QFrame(this);
        separator->setFixedHeight(1);
        separator->setStyleSheet(Theme::style(Theme::rssSeparator));
        layout->addWidget(separator, 1);
        connect(button, &QToolButton::clicked, this, [this] {
            this->collapsed = !this->collapsed;
            button->setArrowType(
                this->collapsed ? Qt::RightArrow : Qt::DownArrow
            );
            this->toggled(this->collapsed);
        });
    }

private:
    bool collapsed;
    std::function<void(bool)> toggled;
    QToolButton *button;
};

} // namespace

RssView::RssView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client), navigation(new QListWidget(this)), articleList(new ArticleList(client, this)) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *toolbar = new QHBoxLayout;
    const int horizontal = Theme::metric("spaceLg");
    const int vertical = Theme::metric("spaceXs");
    toolbar->setContentsMargins(horizontal, vertical, horizontal, vertical);
    toolbar->setSpacing(Theme::metric("spaceSm"));
    layout->addLayout(toolbar);

    auto *sidebarToggle = new QToolButton(this);
    sidebarToggle->setIcon(Icons::get(Icons::Sidebar));
    sidebarToggle->setIconSize(Theme::iconSize("iconStandard"));
    sidebarToggle->setFixedSize(Theme::iconSize("formFieldHeight"));
    sidebarToggle->setAutoRaise(true);
    sidebarToggle->setCheckable(true);
    sidebarToggle->setToolTip("Feed-Seitenleiste einklappen");
    sidebarToggle->setAccessibleName(sidebarToggle->toolTip());
    sidebarToggle->setStyleSheet(Theme::style(R"(
        QToolButton { background: transparent; border: ${borderWidth}px solid transparent; }
        QToolButton:hover { background: ${stateHover}; }
        QToolButton:checked { background: ${stateSelected}; }
        QToolButton:focus { border-color: ${borderFocus}; }
    )"));
    toolbar->addWidget(sidebarToggle);
    search = addSearchField(*toolbar, "Beiträge suchen");
    articleFilter = addFilterComboBox(*toolbar, "Beiträge filtern");
    articleFilter->addItem("Alle Beiträge", static_cast<int>(ArticleFilter::All));
    articleFilter->addItem("Ungelesen", static_cast<int>(ArticleFilter::Unread));
    articleFilter->addItem("Gespeichert", static_cast<int>(ArticleFilter::Bookmarked));

    auto *body = new QHBoxLayout;
    body->setSpacing(0);
    layout->addLayout(body, 1);
    prepareNavigationList(*navigation);
    navigation->setAccessibleName("Feeds");
    navigation->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    navigation->setContextMenuPolicy(Qt::CustomContextMenu);
    body->addWidget(navigation);

    articleList->setAccessibleName("Beiträge");
    articleList->setFrameShape(QFrame::NoFrame);
    articleList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    articleList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    articleList->setResizeMode(QListView::Adjust);
    articleList->setSpacing(0);
    articleList->setMouseTracking(true);
    articleList->viewport()->setAttribute(Qt::WA_Hover);
    articleList->setItemDelegate(new ArticleDelegate(*articleList));
    articleList->setStyleSheet(Theme::style(Theme::flatList));
    body->addWidget(articleList, 1);

    connect(sidebarToggle, &QToolButton::toggled, this, [this, sidebarToggle](const bool collapsed) {
        navigation->setVisible(!collapsed);
        const QString label = collapsed ? "Feed-Seitenleiste ausklappen" : "Feed-Seitenleiste einklappen";
        sidebarToggle->setToolTip(label);
        sidebarToggle->setAccessibleName(label);
    });
    const auto applyFilters = [this] {
        renderArticles();
        articleList->scrollToTop();
    };
    connect(search, &QLineEdit::textChanged, this, applyFilters);
    connect(articleFilter, &QComboBox::currentIndexChanged, this, applyFilters);
    connect(navigation, &QListWidget::currentItemChanged, this, applyFilters);
    connect(navigation, &QListWidget::customContextMenuRequested, this, &RssView::showNavigationContextMenu);
    connect(articleList, &QListWidget::itemClicked, this, &RssView::toggleArticle);
    connect(articleList, &QListWidget::itemDoubleClicked, this, [](const QListWidgetItem *item) {
        openArticle(item->data(UrlRole).toString());
    });
    connect(&apiClient, &ApiClient::rssFeedsReceived, this, [this](const std::vector<RssFeed> &received) {
        feeds = received;
        renderNavigation();
        renderArticles();
    });
    connect(&apiClient, &ApiClient::rssEntriesReceived, this, [this](const std::vector<RssEntry> &received) {
        entries = received;
        updateUnreadCounts();
        renderArticles();
    });

    renderNavigation();
}

void RssView::refresh() {
    apiClient.getRssFeeds();
    apiClient.getRssEntries();
}

void RssView::renderNavigation() {
    const int selectedId = navigation->currentItem() ? navigation->currentItem()->data(feedIdRole).toInt() : allFeedsId;
    const int scrollPosition = navigation->verticalScrollBar()->value();
    const QSignalBlocker blocker(navigation);
    navigation->clear();

    const auto addFeed = [this](const QIcon &icon, const QString &title, const int id) {
        auto *item = new QListWidgetItem(icon, title, navigation);
        item->setData(feedIdRole, id);
        item->setSizeHint(QSize(0, 44));
        return item;
    };
    const QIcon rssIcon = Icons::get(Icons::Rss);
    QListWidgetItem *selected = addFeed(rssIcon, "Alle Feeds", allFeedsId);
    for (const RssFeed &feed : feeds) {
        const QString title = feed.titleIsCustom ? feed.title : displayedTitle(feed.title);
        QPixmap favicon;
        const QIcon icon = !feed.favicon.isEmpty() && favicon.loadFromData(feed.favicon) ? QIcon(favicon) : rssIcon;
        auto *item = addFeed(icon, feed.enabled ? title : title + " – deaktiviert", feed.id);
        if (feed.id == selectedId) {
            selected = item;
        }
    }
    updateUnreadCounts();
    navigation->setCurrentItem(selected);
    navigation->doItemsLayout();
    navigation->verticalScrollBar()->setValue(scrollPosition);
}

void RssView::updateUnreadCounts() {
    QHash<int, int> counts;
    int total = 0;
    for (const RssEntry &entry : entries) {
        if (!entry.isRead) {
            ++counts[entry.feedId];
            ++total;
        }
    }
    for (int row = 0; row < navigation->count(); ++row) {
        auto *item = navigation->item(row);
        const int id = item->data(feedIdRole).toInt();
        const int count = id == allFeedsId ? total : counts.value(id);
        item->setData(NavigationListDelegate::CountRole, count);
        item->setData(Qt::AccessibleDescriptionRole,
                      count == 1 ? "1 ungelesener Beitrag" : QString("%1 ungelesene Beiträge").arg(count));
    }
}

void RssView::renderArticles() {
    const int feedId = navigation->currentItem()->data(feedIdRole).toInt();
    const auto filter = static_cast<ArticleFilter>(articleFilter->currentData().toInt());
    const QString query = search->text().simplified();
    const int scrollPosition = articleList->verticalScrollBar()->value();
    const QSignalBlocker blocker(articleList);
    articleList->clear();

    QString currentGroup;
    for (const RssEntry &entry : entries) {
        if ((feedId != allFeedsId && entry.feedId != feedId)
            || (filter == ArticleFilter::Unread && entry.isRead)
            || (filter == ArticleFilter::Bookmarked && !entry.isBookmarked)
            || std::ranges::find(feeds, entry.feedId, &RssFeed::id) == feeds.end()) {
            continue;
        }

        const QString title = displayedTitle(entry.title).simplified();
        const QString source = entry.feedTitleIsCustom ? entry.feedTitle : displayedTitle(entry.feedTitle);
        const bool expanded = expandedArticles.contains(entry.id);
        const bool matchesTitleOrSource = title.contains(query, Qt::CaseInsensitive)
            || source.contains(query, Qt::CaseInsensitive);
        const QString summary = expanded || !matchesTitleOrSource ? articleSummary(entry.summary) : QString();
        if (!matchesTitleOrSource && !summary.contains(query, Qt::CaseInsensitive)) {
            continue;
        }

        const QDateTime published = entry.publishedAt ? entry.publishedAt->toLocalTime() : QDateTime();
        const QDate date = published.date();
        const QString group = date.isValid() ? date.toString(Qt::ISODate) : QString("without-date");
        if (group != currentGroup) {
            currentGroup = group;
            const QString groupTitle = date.isValid() ? germanUiLocale().toString(date, "dddd, d. MMMM") : QString("Ohne Datum");
            auto *header = new QListWidgetItem(articleList);
            header->setFlags(header->flags() & ~Qt::ItemIsSelectable);
            header->setSizeHint(QSize(0, 36));
            articleList->setItemWidget(header, new DateHeader(
                groupTitle, collapsedArticleGroups.contains(group),
                [this, group](const bool collapsed) {
                    if (collapsed) {
                        collapsedArticleGroups.insert(group);
                    } else {
                        collapsedArticleGroups.remove(group);
                    }
                    for (int row = 0; row < articleList->count(); ++row) {
                        auto *item = articleList->item(row);
                        if (item->data(GroupRole).toString() == group) {
                            item->setHidden(collapsed);
                        }
                    }
                },
                articleList
            ));
        }

        auto *item = new QListWidgetItem(title, articleList);
        item->setData(EntryIdRole, entry.id);
        item->setData(GroupRole, group);
        item->setData(SourceRole, source);
        item->setData(TimeRole, published.toString("HH:mm"));
        item->setData(UrlRole, entry.url);
        item->setData(ReadRole, entry.isRead);
        item->setData(BookmarkRole, entry.isBookmarked);
        QString status = entry.isRead ? "Gelesen" : "Ungelesen";
        if (entry.isBookmarked) {
            status += ", gespeichert";
        }
        item->setData(Qt::AccessibleDescriptionRole, status);
        if (expanded) {
            item->setData(SummaryRole, summary);
        }
        item->setHidden(collapsedArticleGroups.contains(group));
    }

    articleList->doItemsLayout();
    articleList->verticalScrollBar()->setValue(scrollPosition);
}

void RssView::toggleArticle(QListWidgetItem *item) {
    if (!item->data(EntryIdRole).isValid()) {
        return;
    }
    const int id = item->data(EntryIdRole).toInt();
    if (expandedArticles.remove(id)) {
        item->setData(SummaryRole, QString());
    } else {
        const auto entry = std::ranges::find(entries, id, &RssEntry::id);
        const QString summary = articleSummary(entry->summary);
        if (summary.isEmpty()) {
            return;
        }
        expandedArticles.insert(id);
        item->setData(SummaryRole, summary);
    }
    articleList->doItemsLayout();
}

void RssView::openCreateFeedDialog() {
    QDialog dialog(this);
    dialog.setWindowTitle("Feed abonnieren");
    auto *form = new QFormLayout(&dialog);
    auto *urlEdit = new QLineEdit(&dialog);
    urlEdit->setPlaceholderText("https://example.com/feed.xml");
    form->addRow("URL", urlEdit);
    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog
    );
    buttons->button(QDialogButtonBox::Save)->setText("Abonnieren");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    if (execDialog(dialog) != QDialog::Accepted || urlEdit->text().trimmed().isEmpty()) {
        return;
    }
    apiClient.createRssFeed(urlEdit->text().trimmed());
}

void RssView::openFeedDialog(const RssFeed &feed) {
    QDialog dialog(this);
    dialog.setWindowTitle("Feed bearbeiten");
    auto *form = new QFormLayout(&dialog);
    auto *urlEdit = new QLineEdit(feed.url, &dialog);
    urlEdit->setReadOnly(true);
    form->addRow("URL", urlEdit);
    auto *titleEdit = new QLineEdit(feed.title, &dialog);
    form->addRow("Titel", titleEdit);
    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog
    );
    auto *saveButton = buttons->button(QDialogButtonBox::Save);
    saveButton->setText("Speichern");
    saveButton->setEnabled(false);
    connect(titleEdit, &QLineEdit::textChanged, &dialog, [saveButton, originalTitle = feed.title](const QString &text) {
        const QString title = text.trimmed();
        saveButton->setEnabled(!title.isEmpty() && title != originalTitle);
    });
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    titleEdit->setFocus();
    if (execDialog(dialog) == QDialog::Accepted) {
        apiClient.updateRssFeed(feed.id, titleEdit->text().trimmed());
    }
}

void RssView::showNavigationContextMenu(const QPoint &position) {
    const auto *item = navigation->itemAt(position);
    if (!item) {
        return;
    }
    const auto feed = std::ranges::find(feeds, item->data(feedIdRole).toInt(), &RssFeed::id);
    if (feed == feeds.end()) {
        return;
    }
    const RssFeed selectedFeed = *feed;

    QMenu menu(this);
    QAction *refreshAction = menu.addAction("Aktualisieren");
    refreshAction->setEnabled(selectedFeed.enabled);
    QAction *readAction = menu.addAction("Als gelesen markieren");
    QAction *editAction = menu.addAction("Bearbeiten");
    menu.addSeparator();
    QAction *hideAction = menu.addAction("Ausblenden");
    QAction *selected = menu.exec(navigation->viewport()->mapToGlobal(position));
    if (selected == refreshAction) {
        apiClient.refreshRssFeed(selectedFeed.id);
    } else if (selected == readAction) {
        apiClient.markRssFeedRead(selectedFeed.id);
    } else if (selected == editAction) {
        openFeedDialog(selectedFeed);
    } else if (selected == hideAction) {
        apiClient.deleteRssFeed(selectedFeed.id);
    }
}
