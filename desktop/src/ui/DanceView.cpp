#include "DanceView.h"

#include "../api/ApiClient.h"
#include "Theme.h"
#include "VideoPlayer.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QToolButton>

#include <utility>

namespace {
constexpr int thumbnailRole = Qt::UserRole + 1;
constexpr int preferredTileWidth = 176;
constexpr int genreRowHeight = 40;
using ThumbnailLookup = std::function<QPixmap(int)>;

void styleFont(QWidget &widget, const char *size, const char *weight = "fontWeightNormal") {
    auto font = widget.font();
    font.setPixelSize(Theme::metric(size));
    font.setWeight(Theme::fontWeight(weight));
    widget.setFont(font);
}

QLabel *notice(QWidget *parent) {
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setStyleSheet(Theme::style("color: ${textSecondary};"));
    label->hide();
    return label;
}

class GenreRow final : public QStyledItemDelegate {
public:
    explicit GenreRow(QListWidget &list) : QStyledItemDelegate(&list), list(list) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override {
        return {list.viewport()->width(), genreRowHeight + (index.row() == 0 ? Theme::metric("spaceSm") : 0)};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        const QRect row(0, option.rect.top(), list.viewport()->width(), genreRowHeight);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        if (selected) {
            QLinearGradient background(row.topLeft(), row.topRight());
            background.setColorAt(0, Theme::color("stateSelected"));
            background.setColorAt(1, Theme::color("surfaceRaised"));
            painter->fillRect(row, background);
            painter->fillRect(QRect(row.topLeft(), QSize(Theme::metric("accentBorderWidth"), row.height())),
                              Theme::color("accent"));
        } else if (option.state.testFlag(QStyle::State_MouseOver)) {
            painter->fillRect(row, Theme::color("surfaceRaised"));
        }

        const int inset = Theme::metric("spaceMd");
        auto font = option.font;
        if (selected) font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(Theme::color(selected ? "textPrimary" : "textSecondary"));
        painter->drawText(row.adjusted(inset, 0, -inset, 0), Qt::AlignVCenter | Qt::AlignLeft, index.data().toString());
        if (index.row() == 0) {
            const int separatorY = row.bottom() + Theme::metric("spaceXs");
            painter->fillRect(row.left(), separatorY, row.width(), Theme::metric("borderWidth"),
                              Theme::color("borderSubtle"));
        }
        painter->restore();
    }

private:
    QListWidget &list;
};

class DanceGrid final : public QListWidget {
public:
    explicit DanceGrid(QWidget *parent) : QListWidget(parent) {
        setViewMode(QListView::IconMode);
        setFlow(QListView::LeftToRight);
        setWrapping(true);
        setResizeMode(QListView::Adjust);
        setMovement(QListView::Static);
        setUniformItemSizes(true);
        setMouseTracking(true);
        setEditTriggers(QAbstractItemView::NoEditTriggers);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setFrameShape(QFrame::NoFrame);
        setMinimumWidth(145);
        setAccessibleName("Tänze");
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QListWidget::resizeEvent(event);
        const int available = qMax(1, viewport()->width() - 1);
        const int columns = qMax(1, available / preferredTileWidth);
        const int cellWidth = available / columns;
        setGridSize(QSize(cellWidth, cellWidth + Theme::metric("formActionHeight")));
    }
};

class DanceTile final : public QStyledItemDelegate {
public:
    DanceTile(QListWidget &grid, ThumbnailLookup preview)
        : QStyledItemDelegate(&grid), grid(grid), preview(std::move(preview)) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return grid.gridSize();
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const int gap = Theme::metric("spaceMd");
        const int radius = Theme::metric("radiusMd");
        const int side = qMax(1, option.rect.width() - gap);
        const QRect square(option.rect.topLeft(), QSize(side, side));
        const QRect title(square.left(), square.bottom() + 1, side, Theme::metric("formActionHeight"));
        const QRect card = square.united(title);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        const auto pixmap = preview(index.data(thumbnailRole).toInt());

        QPainterPath outline;
        outline.addRoundedRect(QRectF(card), radius, radius);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setClipPath(outline, Qt::IntersectClip);
        painter->fillRect(square, Theme::color("surfaceInput"));
        if (!pixmap.isNull()) {
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            painter->drawPixmap(square, pixmap);
        }
        painter->fillRect(title, Theme::color(selected ? "stateSelected" : hovered ? "stateHover" : "surfaceRaised"));
        const int inset = Theme::metric("spaceSm");
        auto font = option.font;
        font.setPixelSize(Theme::metric("fontBody"));
        font.setWeight(Theme::fontWeight("fontWeightMedium"));
        painter->setFont(font);
        painter->setPen(Theme::color("textPrimary"));
        painter->drawText(title.adjusted(inset, 0, -inset, 0),
                          Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, index.data().toString());
        painter->restore();

        if (selected || hovered || option.state.testFlag(QStyle::State_HasFocus)) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setBrush(Qt::NoBrush);
            painter->setPen(Theme::color(selected || option.state.testFlag(QStyle::State_HasFocus)
                                         ? "borderFocus" : "borderControl"));
            painter->drawRoundedRect(QRectF(card).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
            painter->restore();
        }
    }

private:
    QListWidget &grid;
    ThumbnailLookup preview;
};

class TempoTabs final : public QTabBar {
public:
    explicit TempoTabs(QWidget *parent) : QTabBar(parent) {
        setExpanding(true);
        setUsesScrollButtons(false);
        setDrawBase(false);
        setAccessibleName("Tempo in BPM");
        styleFont(*this, "fontTitle", "fontWeightMedium");
        setStyleSheet(Theme::style(R"(
            QTabBar::tab {
                color: ${textSecondary};
                padding: ${spaceSm}px 0;
                min-height: ${compactFieldHeight}px;
                border-bottom: ${accentBorderWidth}px solid ${borderSubtle};
            }
            QTabBar::tab:hover { background: ${surfaceRaised}; color: ${textPrimary}; }
            QTabBar::tab:selected {
                background: ${surfaceRaised};
                color: ${textPrimary};
                border-bottom-color: ${accent};
            }
        )"));
    }

protected:
    QSize tabSizeHint(int index) const override {
        auto size = QTabBar::tabSizeHint(index);
        size.setWidth(44);
        return size;
    }
    QSize minimumTabSizeHint(int index) const override {
        auto size = tabSizeHint(index);
        size.setWidth(24);
        return size;
    }
};

}

DanceView::DanceView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    const int gap = Theme::metric("spaceMd");
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(gap, gap, gap, gap);
    layout->setSpacing(gap);

    auto *sidebar = new QWidget(this);
    sidebar->setFixedWidth(196);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(0, 0, 0, 0);
    genres = new QListWidget(sidebar);
    genres->setAccessibleName("Tanzgenres");
    genres->setFrameShape(QFrame::NoFrame);
    genres->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    genres->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    genres->setResizeMode(QListView::Adjust);
    genres->setMouseTracking(true);
    genres->setStyleSheet(Theme::style(Theme::transparentListBackground));
    styleFont(*genres, "fontBody");
    genres->setItemDelegate(new GenreRow(*genres));
    auto *all = new QListWidgetItem("Alle Genres", genres);
    all->setData(Qt::UserRole, 0);
    genres->setCurrentItem(all);
    sidebarLayout->addWidget(genres, 1);
    genreNotice = notice(sidebar);
    sidebarLayout->addWidget(genreNotice);
    layout->addWidget(sidebar);
    auto *separator = new QWidget(this);
    separator->setFixedWidth(Theme::metric("borderWidth"));
    separator->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    layout->addWidget(separator);

    splitter = new WorkspaceSplitter(Qt::Horizontal, this);
    layout->addWidget(splitter, 1);
    auto *overview = new QWidget(splitter);
    auto *overviewLayout = new QVBoxLayout(overview);
    overviewLayout->setContentsMargins(0, 0, 0, 0);
    cardsNotice = notice(overview);
    overviewLayout->addWidget(cardsNotice);
    cards = new DanceGrid(overview);
    cards->setItemDelegate(new DanceTile(*cards, [this](const int id) { return thumbnail(id); }));
    overviewLayout->addWidget(cards, 1);
    splitter->addWidget(overview);

    detail = new QScrollArea(splitter);
    detail->setAccessibleName("Tanzdetails");
    detail->setMinimumWidth(280);
    detail->setWidgetResizable(true);
    detail->setFrameShape(QFrame::NoFrame);
    detail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detail->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    auto *content = new QWidget(detail);
    auto *detailLayout = new QVBoxLayout(content);
    detailLayout->setContentsMargins(gap, 0, gap, gap);
    detailLayout->setSpacing(Theme::metric("spaceLg"));
    tabs = new TempoTabs(content);
    detailLayout->addWidget(tabs);

    auto *header = new QHBoxLayout;
    danceName = new QLabel(content);
    danceName->setTextFormat(Qt::PlainText);
    danceName->setWordWrap(true);
    styleFont(*danceName, "fontDocumentTitle", "fontWeightEmphasis");
    header->addWidget(danceName, 1);
    tempoLabel = new QLabel(content);
    styleFont(*tempoLabel, "fontBody", "fontWeightMedium");
    tempoLabel->setStyleSheet(Theme::style("color: ${textSecondary};"));
    header->addWidget(tempoLabel);
    auto *close = new QToolButton(content);
    close->setIcon(Icons::get(Icons::Close));
    close->setAutoRaise(true);
    close->setToolTip("Details schließen");
    close->setAccessibleName("Details schließen");
    header->addWidget(close);
    detailLayout->addLayout(header);
    detailNotice = notice(content);
    detailLayout->addWidget(detailNotice);
    frontPlayer = new VideoPlayer(content);
    sidePlayer = new VideoPlayer(content);
    detailLayout->addWidget(frontPlayer);
    detailLayout->addWidget(sidePlayer);
    detailLayout->addStretch();
    detail->setWidget(content);
    splitter->addWidget(detail);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    detail->hide();

    connect(close, &QToolButton::clicked, this, &DanceView::closeDetails);
    connect(tabs, &QTabBar::currentChanged, this, &DanceView::showTempo);
    connect(genres, &QListWidget::currentItemChanged, this, &DanceView::loadCards);
    const auto open = [this](QListWidgetItem *item) { openDetails(*item); };
    connect(cards, &QListWidget::itemClicked, this, open);
    connect(cards, &QListWidget::itemActivated, this, open);

    apiClient.getDanceGenres(*this, [this](std::optional<std::vector<DanceGenre>> result) {
        if (!result) {
            genreNotice->setText("Tanzgenres konnten nicht geladen werden.");
            genreNotice->show();
            return;
        }
        for (const auto &genre : *result) {
            auto *item = new QListWidgetItem(genre.name, genres);
            item->setData(Qt::UserRole, genre.id);
        }
    });
    loadCards();
}

void DanceView::loadCards() {
    closeDetails();
    cards->clear();
    cardsNotice->setText("Tänze werden geladen …");
    cardsNotice->show();
    const auto *selected = genres->currentItem();
    const int genreId = selected ? selected->data(Qt::UserRole).toInt() : 0;
    apiClient.getDanceCards(genreId, *this, [this, revision = ++cardsRevision](std::optional<std::vector<DanceCard>> result) {
        if (revision != cardsRevision) return;
        if (!result || result->empty()) {
            cardsNotice->setText(result ? "Keine Tänze vorhanden." : "Tänze konnten nicht geladen werden.");
            return;
        }
        cardsNotice->hide();
        for (const auto &card : *result) {
            auto *item = new QListWidgetItem(card.name, cards);
            item->setData(Qt::UserRole, card.id);
            item->setData(thumbnailRole, card.thumbnailAssetId);
        }
    });
}

void DanceView::openDetails(const QListWidgetItem &card) {
    const int id = card.data(Qt::UserRole).toInt();
    if (activeDanceId == id) return;
    activeDanceId = id;
    showTempo(-1);
    tempos.clear();
    {
        const QSignalBlocker blocked(tabs);
        while (tabs->count()) tabs->removeTab(tabs->count() - 1);
    }
    tabs->hide();
    danceName->setText(card.text());
    detailNotice->setText("Tanzdetails werden geladen …");
    detailNotice->show();
    if (detail->isHidden()) {
        detail->show();
        const int width = detailWidth > 0 ? detailWidth : splitter->width() / 2;
        splitter->setSizes({splitter->width() - width, width});
    }
    detail->verticalScrollBar()->setValue(0);
    apiClient.getDanceDetails(id, *this,
        [this, revision = ++detailRevision](std::optional<DanceDetails> result) {
            if (revision != detailRevision) return;
            if (!result) {
                activeDanceId = 0;
                detailNotice->setText("Tanzdetails konnten nicht geladen werden.");
                return;
            }
            danceName->setText(result->name);
            tempos = std::move(result->tempos);
            if (tempos.empty()) {
                detailNotice->setText("Für diesen Tanz sind keine Videos vorhanden.");
                return;
            }
            detailNotice->hide();
            {
                const QSignalBlocker blocked(tabs);
                for (const auto &tempo : tempos) tabs->addTab(QString::number(tempo.bpm));
                tabs->setCurrentIndex(0);
            }
            tabs->show();
            showTempo(0);
        });
}

void DanceView::closeDetails() {
    ++detailRevision;
    activeDanceId = 0;
    showTempo(-1);
    tempos.clear();
    if (!detail->isHidden()) detailWidth = splitter->sizes().at(1);
    detail->hide();
}

void DanceView::showTempo(const int index) {
    const DanceVideo *front = nullptr;
    const DanceVideo *side = nullptr;
    tempoLabel->clear();
    if (index >= 0 && index < static_cast<int>(tempos.size())) {
        const auto &tempo = tempos[index];
        tempoLabel->setText(QStringLiteral("%1 BPM").arg(tempo.bpm));
        for (const auto &video : tempo.videos) {
            if (video.camera == "c01") front = &video;
            else if (video.camera == "c02") side = &video;
        }
    }
    const auto setVideo = [](VideoPlayer &player, const DanceVideo *video, const QString &title) {
        if (video) {
            player.setSource(ApiClient::mediaAssetUrl(video->assetId), title, {}, video->size);
        } else {
            player.setSource({});
        }
        player.setVisible(video != nullptr);
    };
    setVideo(*frontPlayer, front, "Vorderansicht – Kamera 1");
    setVideo(*sidePlayer, side, "Seitenansicht – Kamera 2");
}

QPixmap DanceView::thumbnail(const int assetId) {
    if (assetId == 0) return {};
    if (const auto *pixmap = thumbnails.object(assetId)) return *pixmap;
    if (thumbnailRequests.size() >= 8 || thumbnailRequests.contains(assetId)) return {};
    thumbnailRequests.insert(assetId);
    apiClient.getMediaThumbnail(assetId, *this, [this, assetId](const QPixmap &pixmap) {
        thumbnailRequests.remove(assetId);
        thumbnails.insert(assetId, new QPixmap(pixmap));
        cards->viewport()->update();
    });
    return {};
}
