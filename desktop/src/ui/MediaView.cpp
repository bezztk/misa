#include "MediaView.h"
#include "Theme.h"
#include "ListUi.h"

#include "../api/ApiClient.h"
#include "ContextMenuStyle.h"
#include "CoverCard.h"
#include "MediaDetailView.h"
#include "MediaImages.h"
#include "MediaImportDialog.h"
#include "MediaUi.h"
#include "UiLocale.h"
#include "resources/Icons.h"

#include <QActionGroup>
#include <QCache>
#include <QComboBox>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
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

namespace {
constexpr QSize largeMediaPosterSize{220, 330};

enum MediaRole {
    EntityIdRole = Qt::UserRole,
    OriginalTitleRole,
    MediaTypeRole,
    YearRole,
    PosterFileRole,
    WatchStatusRole,
    RatingRole,
    GenresRole
};

class MediaCardDelegate final : public QStyledItemDelegate {
public:
    MediaCardDelegate(QListWidget *grid, const std::vector<MetadataItem> &ratingOptions)
        : QStyledItemDelegate(grid),
          placeholder(grid->style()->standardIcon(QStyle::SP_MediaPlay)),
          ratingOptions(ratingOptions) {}

    void clearPosters() { posters.clear(); }

    void setImageSize(const QSize &size) {
        cardLayout.imageSize = size;
        clearPosters();
    }

    QSize gridSize() const { return cardLayout.gridSize(); }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return cardLayout.size();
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
        paintCoverCard(*painter, option, poster, placeholder,
            index.data(Qt::DisplayRole).toString(), caption, cardLayout);

        const QRect textArea = coverCardTextArea(option.rect.topLeft(), cardLayout)
            .translated(0, cardLayout.extraTitleHeight());
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        QFont metaFont = option.font;
        metaFont.setPixelSize(Theme::metric("fontCaption"));
        painter->setFont(metaFont);

        const MediaWatchStatus status = mediaWatchStatus(index.data(WatchStatusRole).toInt());
        const QRect statusRow(textArea.left(), textArea.top() + 52, textArea.width(), 17);
        if (!status.text.isEmpty()) {
            painter->setBrush(status.color);
            painter->setPen(Qt::NoPen);
            painter->drawEllipse(QPointF(statusRow.left() + 3, statusRow.center().y()), 3, 3);
            painter->setPen(status.color);
            painter->drawText(statusRow.adjusted(11, 0, 0, 0), coverCardTextFlags, status.text);
        }

        const int ratingId = index.data(RatingRole).toInt();
        const auto rating = std::find_if(ratingOptions.begin(), ratingOptions.end(),
            [ratingId](const MetadataItem &option) { return option.id == ratingId; });
        if (rating != ratingOptions.end()) {
            painter->setPen(Theme::color("mediaWarning"));
            painter->drawText(
                QRect(textArea.left(), textArea.top() + 72, textArea.width(), 17),
                coverCardTextFlags, rating->displayName.value()
            );
        }
        painter->restore();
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
            qRound(cardLayout.imageSize.width() * devicePixelRatio),
            qRound(cardLayout.imageSize.height() * devicePixelRatio)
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
    const std::vector<MetadataItem> &ratingOptions;
    mutable QCache<QString, QPixmap> posters{32 * 1024};
    CoverCardLayout cardLayout{.twoLineTitle = true, .hoverOutline = true};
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

    overview = new QWidget(pages);
    pages->addWidget(overview);
    auto *layout = new QVBoxLayout(overview);
    layout->setContentsMargins(Theme::metric("spaceLg"), Theme::metric("spaceLg"), Theme::metric("spaceXs"), 0);
    layout->setSpacing(Theme::metric("spaceLg"));
    const QMargins margins = layout->contentsMargins();
    setMinimumWidth(CoverCardLayout{.imageSize = largeMediaPosterSize}.gridSize().width()
                    + margins.left() + margins.right()
                    + style()->pixelMetric(QStyle::PM_ScrollBarExtent));

    auto *libraryControls = new QVBoxLayout();
    libraryControls->setSpacing(Theme::metric("spaceSm"));
    layout->addLayout(libraryControls);
    auto *toolbar = new QHBoxLayout;
    libraryControls->addLayout(toolbar);
    toolbar->setContentsMargins(0, 0, Theme::metric("spaceLg"), 0);
    toolbar->setSpacing(Theme::metric("spaceSm"));
    search = addSearchField(*toolbar, "Medienbestand durchsuchen");

    typeFilter = addFilterComboBox(*toolbar, "Medientyp");
    typeFilter->setObjectName("mediaFilter");
    typeFilter->addItem("Alle", QString());
    typeFilter->addItem("Filme", "movie");
    typeFilter->addItem("Serien", "tv");
    typeFilter->setMinimumWidth(100);

    watchStatusFilter = addFilterComboBox(*toolbar, "Sichtungsstatus");
    watchStatusFilter->setObjectName("mediaWatchStatusFilter");
    watchStatusFilter->addItem("Alle Status", 0);
    addMediaWatchStatuses(*watchStatusFilter);

    genreFilter = addFilterComboBox(*toolbar, "Genres");
    genreFilter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    genreFilter->setMinimumContentsLength(12);
    genreFilter->addItem("Alle Genres", QString());

    auto *summary = new QHBoxLayout();
    summary->setContentsMargins(0, 0, Theme::metric("spaceLg"), 0);
    libraryControls->addLayout(summary);
    visibleCount = new QLabel(overview);
    visibleCount->setObjectName("mediaVisibleCount");
    visibleCount->hide();
    summary->addWidget(visibleCount);
    summary->addStretch(1);
    auto *cardSize = addFilterComboBox(*summary, "Kartengröße");
    cardSize->setProperty(compactComboBoxProperty, true);
    cardSize->setFixedHeight(Theme::metric("compactFieldHeight"));
    cardSize->addItem("Kompakt", coverCardImageSize);
    cardSize->addItem("Groß", largeMediaPosterSize);
    setMinimumWidth(qMax(minimumWidth(), layout->minimumSize().width()));

    content = new QStackedWidget(overview);
    notice = new QLabel("Medien werden geladen …", content);
    notice->setObjectName("mediaNotice");
    notice->setAlignment(Qt::AlignCenter);
    notice->setWordWrap(true);
    content->addWidget(notice);

    grid = new QListWidget(content);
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
    grid->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    auto *cardDelegate = new MediaCardDelegate(grid, apiClient.metadata().mediaRatings);
    grid->setItemDelegate(cardDelegate);
    grid->setGridSize(cardDelegate->gridSize());
    grid->viewport()->setMouseTracking(true);
    grid->viewport()->installEventFilter(this);
    content->addWidget(grid);
    layout->addWidget(content, 1);

    detail = new MediaDetailView(apiClient, pages);
    pages->addWidget(detail);
    connect(detail, &MediaDetailView::backRequested, this, &MediaView::showOverview);
    connect(grid, &QListWidget::itemClicked, this, [this](const QListWidgetItem *item) {
        showDetails(item->data(EntityIdRole).toInt());
    });
    connect(search, &QLineEdit::textChanged, this, &MediaView::applyFilters);
    connect(typeFilter, &QComboBox::currentIndexChanged, this, &MediaView::applyFilters);
    connect(watchStatusFilter, &QComboBox::currentIndexChanged, this, &MediaView::applyFilters);
    connect(genreFilter, &QComboBox::currentIndexChanged, this, &MediaView::applyFilters);
    connect(cardSize, &QComboBox::currentIndexChanged, this, [this, cardSize, cardDelegate] {
        cardDelegate->setImageSize(cardSize->currentData().toSize());
        grid->setGridSize(cardDelegate->gridSize());
        grid->doItemsLayout();
    });
    connect(&apiClient, &ApiClient::metadataReceived, grid, [this] {
        grid->viewport()->update();
    });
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
                    visibleCount->hide();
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
    connect(&apiClient, &ApiClient::mediaRatingUpdateFinished, this,
            [this](int, std::optional<MediaRating>, const bool successful) {
                if (successful) {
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
        if (entry.personalRating) {
            item->setData(RatingRole, static_cast<int>(*entry.personalRating));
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

    QMenu menu(this);
    QMenu *statusMenu = menu.addMenu("Status bearbeiten");
    auto *statuses = new QActionGroup(statusMenu);
    for (int statusId = 1; statusId <= 5; ++statusId) {
        QAction *action = statusMenu->addAction(mediaWatchStatus(statusId).text);
        statuses->addAction(action);
        action->setData(statusId);
        action->setCheckable(true);
        action->setChecked(statusId == currentStatus);
    }

    menu.addSeparator();
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");
    const QAction *selected = menu.exec(grid->viewport()->mapToGlobal(position));
    if (selected == remove) {
        QMessageBox confirm(QMessageBox::Question, "Bibliothekseintrag löschen",
            QString("„%1“ aus der Bibliothek löschen?").arg(title),
            QMessageBox::Yes | QMessageBox::No, window());
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::No);
        if (confirm.exec() == QMessageBox::Yes) {
            apiClient.deleteMedia(entityId);
        }
    } else if (selected) {
        const int statusId = selected->data().toInt();
        if (statusId != currentStatus) {
            apiClient.updateMediaWatchStatus(entityId, statusId);
        }
    }
}

void MediaView::applyFilters() {
    if (!mediaLoaded) {
        return;
    }
    const QString term = search->text().trimmed();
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
        const bool visible = matchesType && matchesStatus && matchesTerm && matchesGenre;
        item->setHidden(!visible);
        matches += visible;
    }
    visibleCount->setText(matches == 1 ? QStringLiteral("1 Medium")
        : QString("%1 Medien").arg(germanUiLocale().toString(matches)));
    visibleCount->show();
    if (matches > 0) {
        content->setCurrentWidget(grid);
    } else {
        notice->setText(grid->count() == 0
            ? "Noch keine Filme oder Serien importiert."
            : "Keine Medien gefunden.");
        content->setCurrentWidget(notice);
    }
}
