#include "MediaView.h"
#include "Theme.h"
#include "ListUi.h"

#include "../api/ApiClient.h"
#include "CatalogWidgets.h"
#include "CoverCard.h"
#include "EntityContextMenu.h"
#include "MediaDetailView.h"
#include "MediaImages.h"
#include "MediaImportDialog.h"
#include "MediaUi.h"
#include "ViewTemplate.h"
#include "resources/Icons.h"

#include <QCache>
#include <QComboBox>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr CoverCardLayout mediaCardLayout{
    .imageSize = {220, 330},
    .textHeight = 78,
    .twoLineTitle = true,
    .hoverOutline = true
};

enum MediaRole {
    EntityIdRole = Qt::UserRole,
    OriginalTitleRole,
    MediaTypeRole,
    YearRole,
    PosterFileRole,
    WatchStatusRole,
    TitleColorRole,
    FavoriteRole,
    GenresRole
};

class MediaCardDelegate final : public QStyledItemDelegate {
public:
    explicit MediaCardDelegate(QListWidget *grid)
        : QStyledItemDelegate(grid),
          placeholder(grid->style()->standardIcon(QStyle::SP_MediaPlay)) {}

    void clearPosters() { posters.clear(); }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return mediaCardLayout.size();
    }

    void paint(
        QPainter *painter,
        const QStyleOptionViewItem &option,
        const QModelIndex &index
    ) const override {
        const QPixmap poster = loadPoster(
            index.data(PosterFileRole).toString(), painter->device()->devicePixelRatioF()
        );
        const QString year = index.data(YearRole).toString();
        const QString mediaType = index.data(MediaTypeRole).toString() == "tv" ? "Serie" : "Film";
        const QString caption = year.isEmpty() ? mediaType : QString("%1 · %2").arg(year, mediaType);
        const auto color = index.data(TitleColorRole).value<QColor>();
        paintCoverCard(*painter, option, poster, placeholder,
            index.data(Qt::DisplayRole).toString(), caption, mediaCardLayout,
            color.isValid() ? color : Theme::color("textSecondary"), index.data(FavoriteRole).toBool());

        const MediaWatchStatus status = mediaWatchStatus(index.data(WatchStatusRole).toInt());
        if (!status.text.isEmpty()) {
            const QRect textArea = coverCardTextArea(option.rect.topLeft(), mediaCardLayout)
                .translated(0, mediaCardLayout.extraTitleHeight());
            const QRect statusRow(textArea.left(), textArea.top() + 52, textArea.width(), 17);
            QFont statusFont = option.font;
            statusFont.setPixelSize(Theme::metric("fontCaption") + 1);
            painter->save();
            painter->setFont(statusFont);
            painter->setPen(status.color);
            painter->drawText(statusRow, coverCardTextFlags, status.text);
            painter->restore();
        }
    }

private:
    QPixmap loadPoster(const QString &file, const qreal devicePixelRatio) const {
        if (file.isEmpty()) {
            return {};
        }
        const QString key = file + '|' + QString::number(devicePixelRatio);
        if (const QPixmap *cached = posters.object(key)) {
            return *cached;
        }

        QImageReader reader(file);
        const QSize target(
            qRound(mediaCardLayout.imageSize.width() * devicePixelRatio),
            qRound(mediaCardLayout.imageSize.height() * devicePixelRatio)
        );
        if (const QSize source = reader.size(); source.isValid()) {
            reader.setScaledSize(source.scaled(target, Qt::KeepAspectRatioByExpanding));
        }
        const QPixmap poster = QPixmap::fromImage(reader.read());
        const int sizeKiB = qMax(1, poster.width() * poster.height() * 4 / 1024);
        posters.insert(key, new QPixmap(poster), sizeKiB);
        return poster;
    }

    QIcon placeholder;
    mutable QCache<QString, QPixmap> posters{32 * 1024};
};
}

MediaView::MediaView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    setObjectName("mediaView");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(Theme::style(Theme::mediaLibrary));

    auto *pageLayout = new QVBoxLayout(this);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pages = new QStackedWidget(this);
    pageLayout->addWidget(pages);

    overview = new ViewTemplate("Medienbestand durchsuchen", {
        {"Film oder Serie importieren", [this] { openImportDialog(); }, Icons::get(Icons::Add)},
    }, pages);
    pages->addWidget(overview);

    auto *library = new QWidget(overview);
    auto *layout = new QVBoxLayout(library);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    library->setMinimumWidth(mediaCardLayout.gridSize().width()
                            + style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 1);

    auto *filters = new QWidget(overview);
    auto *controls = new QVBoxLayout(filters);
    controls->setContentsMargins(0, 0, 0, 0);
    const int spacing = Theme::metric("spaceXs");
    controls->setSpacing(spacing);

    auto *typeLabel = new QLabel("Medientyp", filters);
    controls->addWidget(typeLabel);
    typeFilter = addFilterComboBox(*controls, "Medientyp");
    typeLabel->setBuddy(typeFilter);
    typeFilter->setObjectName("mediaFilter");
    typeFilter->addItem("Alle Filmwerke", QString());
    typeFilter->addItem("Filme", "movie");
    typeFilter->addItem("Serien", "tv");

    controls->addSpacing(spacing);
    auto *watchStatusLabel = new QLabel("Sichtungsstatus", filters);
    controls->addWidget(watchStatusLabel);
    watchStatusFilter = addFilterComboBox(*controls, "Sichtungsstatus");
    watchStatusLabel->setBuddy(watchStatusFilter);
    watchStatusFilter->setObjectName("mediaWatchStatusFilter");
    watchStatusFilter->addItem("Alle Status", 0);
    addMediaWatchStatuses(*watchStatusFilter);

    controls->addSpacing(spacing);
    auto *genreLabel = new QLabel("Genre", filters);
    controls->addWidget(genreLabel);
    genreFilter = addFilterComboBox(*controls, "Genre");
    genreLabel->setBuddy(genreFilter);
    genreFilter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    genreFilter->setMinimumContentsLength(12);
    genreFilter->addItem("Alle Genres", QString());
    overview->addTagFilters(apiClient, filters);

    content = new QStackedWidget(library);
    notice = new QLabel("Medien werden geladen …", content);
    notice->setObjectName("mediaNotice");
    notice->setAlignment(Qt::AlignCenter);
    notice->setWordWrap(true);
    content->addWidget(notice);

    grid = new CenteredCardGrid(content);
    grid->setObjectName("coverCardGrid");
    grid->setAccessibleName("Film- und Serienübersicht");
    grid->setViewMode(QListView::IconMode);
    grid->setFlow(QListView::LeftToRight);
    grid->setWrapping(true);
    grid->setResizeMode(QListView::Adjust);
    grid->setMovement(QListView::Static);
    grid->setUniformItemSizes(true);
    grid->setSelectionMode(QAbstractItemView::NoSelection);
    grid->setContextMenuPolicy(Qt::CustomContextMenu);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    grid->setItemDelegate(new MediaCardDelegate(grid));
    grid->setGridSize(mediaCardLayout.gridSize());
    grid->viewport()->setMouseTracking(true);
    grid->viewport()->installEventFilter(this);
    content->addWidget(grid);
    layout->addWidget(content, 1);
    overview->addContentWidget(library, grid);

    detail = new MediaDetailView(apiClient, pages);
    pages->addWidget(detail);
    connect(detail, &MediaDetailView::backRequested, this, &MediaView::showOverview);
    connect(grid, &QListWidget::itemClicked, this, [this](const QListWidgetItem *item) {
        showDetails(item->data(EntityIdRole).toInt());
    });
    connect(overview, &ViewTemplate::searchTextChanged, this, &MediaView::applyFilters);
    connect(overview, &ViewTemplate::tagFiltersChanged, this, &MediaView::applyFilters);
    connect(typeFilter, &QComboBox::currentIndexChanged, this, &MediaView::applyFilters);
    connect(watchStatusFilter, &QComboBox::currentIndexChanged, this, &MediaView::applyFilters);
    connect(genreFilter, &QComboBox::currentIndexChanged, this, &MediaView::applyFilters);
    connect(grid, &QListWidget::customContextMenuRequested,
            this, &MediaView::showCardContextMenu);
    connect(&apiClient, &ApiClient::mediaReceived, this,
            [this](const int id, const std::vector<Media> &media) {
                if (id == requestId) {
                    showMedia(media);
                }
            });
    connect(&apiClient, &ApiClient::mediaLoadFailed, this, [this](const int id) {
        if (id == requestId) {
            notice->setText("Der Medienbestand konnte nicht geladen werden.");
            overview->setStatusText({});
            content->setCurrentWidget(notice);
        }
    });
    connect(&apiClient, &ApiClient::mediaImported, this, &MediaView::refresh);
    connect(&apiClient, &ApiClient::mediaDeleted, this, &MediaView::refresh);
    connect(&apiClient, &ApiClient::mediaPersonalDataUpdateFinished, this, [this](int, const bool successful) {
        if (successful) {
            refresh();
        }
    });
    connect(&apiClient, &ApiClient::tagCatalogChanged, this, &MediaView::refresh);
    connect(&apiClient, &ApiClient::entityTagsChanged, this, [this](int, const int entityTypeId) {
        if (entityTypeId == mediaEntityTypeId) {
            refresh();
        }
    });
}

void MediaView::refresh() {
    if (!mediaLoaded) {
        notice->setText("Medien werden geladen …");
    }
    requestId = apiClient.getMedia();
}

void MediaView::openImportDialog() {
    MediaImportDialog dialog(apiClient, window());
    dialog.exec();
}

void MediaView::showOverview() {
    pages->setCurrentWidget(overview);
}

bool MediaView::eventFilter(QObject *watched, QEvent *event) {
    auto *viewport = grid->viewport();
    if (watched == viewport) {
        if (event->type() == QEvent::MouseMove) {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (grid->itemAt(mouse->position().toPoint())) {
                viewport->setCursor(Qt::PointingHandCursor);
            } else {
                viewport->unsetCursor();
            }
        } else if (event->type() == QEvent::Leave) {
            viewport->unsetCursor();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void MediaView::showMedia(const std::vector<Media> &entries) {
    const int scrollPosition = grid->verticalScrollBar()->value();
    mediaLoaded = true;
    media = entries;
    if (pages->currentWidget() == detail) {
        const auto active = std::ranges::find(media, activeMediaId, &Media::entityId);
        if (active != media.end()) {
            detail->setTitleTags(active->tags);
        }
    }
    static_cast<MediaCardDelegate *>(grid->itemDelegate())->clearPosters();
    grid->clear();
    QSet<QString> availableGenres;
    for (const Media &entry : media) {
        const QString title = entry.displayTitle();
        auto *item = new QListWidgetItem(title);
        item->setToolTip("<p>" + title.toHtmlEscaped() + "</p>");
        item->setData(EntityIdRole, entry.entityId);
        item->setData(OriginalTitleRole, entry.originalTitle);
        item->setData(MediaTypeRole, entry.mediaType);
        if (entry.releaseDate.isValid()) {
            item->setData(YearRole, QString::number(entry.releaseDate.year()));
        }
        item->setData(PosterFileRole, mediaImageFile(mediaImagePath(entry, "poster", entry.posterPath)));
        item->setData(WatchStatusRole, entry.watchStatusId);
        item->setData(GenresRole, entry.genres);
        for (const QString &genre : entry.genres) {
            availableGenres.insert(genre);
        }
        item->setData(TitleColorRole, EntityTitle::ratingColor(entry.tags));
        const bool favorite = EntityTitle::isFavorite(entry.tags);
        item->setData(FavoriteRole, favorite);
        if (favorite) {
            item->setData(Qt::AccessibleDescriptionRole, QStringLiteral("Favorit"));
        }
        grid->addItem(item);
    }
    const QString selectedGenre = genreFilter->currentData().toString();
    QStringList genres = availableGenres.values();
    std::sort(genres.begin(), genres.end(), [](const QString &left, const QString &right) {
        return QString::localeAwareCompare(left, right) < 0;
    });
    {
        const QSignalBlocker blocker(genreFilter);
        genreFilter->clear();
        genreFilter->addItem("Alle Genres", QString());
        for (const QString &genre : genres) {
            genreFilter->addItem(genre, genre);
        }
        genreFilter->setCurrentIndex(qMax(0, genreFilter->findData(selectedGenre)));
    }
    {
        const QSignalBlocker blocker(overview);
        overview->setTagFilterEntries(media, &Media::tags);
    }
    applyFilters();
    grid->doItemsLayout();
    grid->verticalScrollBar()->setValue(scrollPosition);
}

void MediaView::showDetails(const int entityId) {
    const auto entry = std::find_if(media.begin(), media.end(), [entityId](const Media &item) {
        return item.entityId == entityId;
    });
    if (entry == media.end()) {
        return;
    }

    activeMediaId = entityId;
    detail->setMedia(*entry);
    pages->setCurrentWidget(detail);
}

void MediaView::showCardContextMenu(const QPoint &position) {
    const QListWidgetItem *item = grid->itemAt(position);
    if (!item) {
        return;
    }
    const int entityId = item->data(EntityIdRole).toInt();
    const int currentStatus = item->data(WatchStatusRole).toInt();
    const QString title = item->text();

    EntityContextMenu::Action statusMenu{.label = "Status bearbeiten"};
    for (int statusId = 1; statusId <= 5; ++statusId) {
        statusMenu.children.push_back({
            .label = mediaWatchStatus(statusId).text,
            .run = [this, entityId, statusId, currentStatus] {
                if (statusId != currentStatus) {
                    apiClient.updateMediaWatchStatus(entityId, statusId);
                }
            },
            .checked = statusId == currentStatus
        });
    }
    EntityContextMenu::popup(*this, apiClient, mediaEntityTypeId, entityId,
        grid->viewport()->mapToGlobal(position), {
            .remove = [this, entityId, title] {
                QMessageBox confirm(QMessageBox::Question, "Bibliothekseintrag löschen",
                    QString("„%1“ aus der Bibliothek löschen?").arg(title),
                    QMessageBox::Yes | QMessageBox::No, window());
                confirm.setTextFormat(Qt::PlainText);
                confirm.setDefaultButton(QMessageBox::No);
                if (confirm.exec() == QMessageBox::Yes) {
                    apiClient.deleteMedia(entityId);
                }
            },
            .extra = {std::move(statusMenu)}
        });
}

void MediaView::applyFilters() {
    if (!mediaLoaded) {
        return;
    }
    const QString term = overview->searchText().trimmed();
    const QString mediaType = typeFilter->currentData().toString();
    const int watchStatusId = watchStatusFilter->currentData().toInt();
    const QString genre = genreFilter->currentData().toString();
    int matches = 0;
    for (int row = 0; row < grid->count(); ++row) {
        QListWidgetItem *item = grid->item(row);
        const bool matchesType = mediaType.isEmpty()
            || item->data(MediaTypeRole).toString() == mediaType;
        const bool matchesStatus = watchStatusId == 0
            || item->data(WatchStatusRole).toInt() == watchStatusId;
        const bool matchesTerm = term.isEmpty()
            || item->text().contains(term, Qt::CaseInsensitive)
            || item->data(OriginalTitleRole).toString().contains(term, Qt::CaseInsensitive);
        const bool matchesGenre = genre.isEmpty() || item->data(GenresRole).toStringList().contains(genre);
        const bool visible = matchesType && matchesStatus && matchesTerm && matchesGenre
            && overview->matchesTagFilters(media[row].tags);
        item->setHidden(!visible);
        matches += visible;
    }
    grid->setVisibleCardCount(matches);
    overview->setStatusCount(matches, "Medium", "Medien");
    if (matches > 0) {
        content->setCurrentWidget(grid);
    } else {
        notice->setText(grid->count() == 0
            ? "Noch keine Filme oder Serien importiert."
            : "Keine Medien gefunden.");
        content->setCurrentWidget(notice);
    }
}
