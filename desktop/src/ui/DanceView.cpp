#include "DanceView.h"

#include "../api/ApiClient.h"
#include "Theme.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QAudioOutput>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QListWidget>
#include <QMediaPlayer>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QToolButton>
#include <QVideoFrame>
#include <QVideoSink>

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

QString videoTime(const qint64 milliseconds) {
    const auto seconds = milliseconds / 1000;
    return QStringLiteral("%1:%2").arg(seconds / 60, 2, 10, QLatin1Char('0'))
                                   .arg(seconds % 60, 2, 10, QLatin1Char('0'));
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

class DanceVideoDisplay final : public QWidget {
public:
    DanceVideoDisplay(ThumbnailLookup preview, QWidget *parent)
        : QWidget(parent), sink(new QVideoSink(this)), preview(std::move(preview)) {
        QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        policy.setHeightForWidth(true);
        setSizePolicy(policy);
    }

    QVideoSink *videoSink() const { return sink; }

    void setPreview(const int id, const QSize &size) {
        assetId = id;
        videoSize = size;
        frame = {};
        sink->setVideoFrame({});
        updateGeometry();
        update();
    }

    void presentFrame(const QVideoFrame &next, const bool playing) {
        // Keep the poster until playback starts, then also display frames from paused seeks.
        if (!next.isValid() || (!playing && !frame.isValid())) return;
        frame = next;
        update();
    }

    void refreshPreview(const int id) {
        if (assetId == id && !frame.isValid()) update();
    }

    QSize sizeHint() const override { return {320, heightForWidth(320)}; }
    QSize minimumSizeHint() const override { return {0, 0}; }
    int heightForWidth(int width) const override {
        return videoSize.width() > 0 ? qRound(width * double(videoSize.height()) / videoSize.width()) : 0;
    }

protected:
    void paintEvent(QPaintEvent *) override {
        const int radius = Theme::metric("radiusMd");
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath outline;
        outline.addRoundedRect(QRectF(rect()), radius, radius);
        painter.setClipPath(outline);
        const auto background = Theme::color("surfaceInput");
        painter.fillRect(rect(), background);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);

        if (frame.isValid()) {
            frame.paint(&painter, QRectF(rect()), {.backgroundColor = background});
            return;
        }

        const auto pixmap = preview(assetId);
        if (pixmap.isNull()) return;

        QRect target(QPoint(), pixmap.deviceIndependentSize().toSize().scaled(size(), Qt::KeepAspectRatio));
        target.moveCenter(rect().center());
        painter.drawPixmap(target, pixmap);
    }

private:
    QVideoSink *sink;
    ThumbnailLookup preview;
    int assetId = 0;
    QSize videoSize;
    QVideoFrame frame;
};
}

class DanceVideoPlayer final : public QWidget {
public:
    DanceVideoPlayer(const QString &title, ThumbnailLookup preview, QWidget *parent)
        : QWidget(parent), player(new QMediaPlayer(this)) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(Theme::metric("spaceSm"));
        auto *heading = new QLabel(title, this);
        styleFont(*heading, "fontTitle", "fontWeightEmphasis");
        layout->addWidget(heading);

        auto *frame = new QWidget(this);
        frame->setObjectName("dancePlayerFrame");
        frame->setAttribute(Qt::WA_StyledBackground);
        frame->setStyleSheet(Theme::style(R"(
            QWidget#dancePlayerFrame {
                background: ${surfaceRaised};
                border: ${borderWidth}px solid ${borderSubtle};
                border-radius: ${radiusLg}px;
            }
            QPushButton {
                background: ${surfaceInput};
                color: ${textPrimary};
                border: ${borderWidth}px solid ${borderSubtle};
                border-radius: ${radiusMd}px;
                padding: ${spaceXs}px ${spaceSm}px;
            }
            QPushButton:hover:enabled { background: ${stateHover}; }
            QPushButton:pressed { background: ${statePressed}; }
            QPushButton:focus { border-color: ${borderFocus}; }
            QPushButton:disabled { color: ${textDisabled}; }
            QSlider::groove:horizontal {
                background: ${borderControl};
                height: ${spaceXs}px;
                border-radius: ${radiusSm}px;
            }
            QSlider::sub-page:horizontal {
                background: ${accent};
                border-radius: ${radiusSm}px;
            }
            QSlider::handle:horizontal {
                background: ${primaryAction};
                width: ${iconTiny}px;
                margin: -${spaceXs}px 0;
                border-radius: ${radiusLg}px;
            }
            QSlider::handle:horizontal:disabled { background: ${borderControl}; }
        )"));
        auto *frameLayout = new QVBoxLayout(frame);
        const int inset = Theme::metric("spaceXs");
        frameLayout->setContentsMargins(inset, inset, inset, inset);
        frameLayout->setSpacing(Theme::metric("spaceXs"));
        display = new DanceVideoDisplay(std::move(preview), frame);
        frameLayout->addWidget(display);
        status = notice(frame);
        frameLayout->addWidget(status);

        play = new QPushButton(frame);
        seek = new QSlider(Qt::Horizontal, frame);
        time = new QLabel(frame);
        styleFont(*time, "fontCaption");
        time->setStyleSheet(Theme::style("color: ${textSecondary};"));
        auto *controls = new QHBoxLayout;
        controls->setContentsMargins(inset, inset, inset, inset);
        controls->setSpacing(Theme::metric("spaceMd"));
        controls->addWidget(play);
        controls->addWidget(seek, 1);
        controls->addWidget(time);
        frameLayout->addLayout(controls);
        layout->addWidget(frame);

        seek->setAccessibleName(title + " – Wiedergabeposition");
        seek->setRange(0, 1000);
        player->setAudioOutput(new QAudioOutput(this));
        auto *sink = display->videoSink();
        player->setVideoSink(sink);
        connect(play, &QPushButton::clicked, this, [this] {
            if (player->isPlaying()) player->pause();
            else player->play();
        });
        connect(player, &QMediaPlayer::playingChanged, this, [this, sink](const bool playing) {
            updateButton(playing);
            if (playing) display->presentFrame(sink->videoFrame(), true);
        });
        connect(sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
            display->presentFrame(frame, player->isPlaying());
        });
        connect(player, &QMediaPlayer::durationChanged, this, &DanceVideoPlayer::updateTime);
        connect(player, &QMediaPlayer::positionChanged, this, &DanceVideoPlayer::updateTime);
        connect(player, &QMediaPlayer::seekableChanged, seek, &QSlider::setEnabled);
        connect(seek, &QSlider::actionTriggered, this, [this] {
            player->setPosition(player->duration() * seek->sliderPosition() / 1000);
        });
        connect(player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &error) {
            if (player->source().isEmpty()) return;
            status->setText("Das Video konnte nicht wiedergegeben werden. " + error);
            status->show();
            play->setEnabled(false);
        });
        setVideo(nullptr);
    }

    void setVideo(const DanceVideo *video) {
        player->stop();
        player->setSource({});
        display->setPreview(video ? video->assetId : 0, video ? video->size : QSize());
        status->hide();
        seek->setEnabled(false);
        updateButton(false);
        if (!video) {
            hide();
            return;
        }
        durationMs = video->durationMs;
        updateTime();
        play->setEnabled(true);
        show();
        player->setSource(ApiClient::mediaAssetUrl(video->assetId));
    }

    void pause() { player->pause(); }
    void refreshPreview(const int assetId) { display->refreshPreview(assetId); }

private:
    void updateButton(bool playing) {
        play->setText(playing ? "Pause" : "Wiedergabe");
        play->setIcon(Icons::get(playing ? Icons::Pause : Icons::Play));
    }

    void updateTime() {
        const qint64 total = player->duration() > 0 ? player->duration() : durationMs;
        time->setText(videoTime(player->position()) + " / " + videoTime(total));
        if (!seek->isSliderDown()) seek->setValue(total > 0 ? int(player->position() * 1000 / total) : 0);
    }

    QMediaPlayer *player;
    DanceVideoDisplay *display;
    QPushButton *play;
    QSlider *seek;
    QLabel *time;
    QLabel *status;
    qint64 durationMs = 0;
};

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
    const auto preview = [this](const int id) { return thumbnail(id); };
    frontPlayer = new DanceVideoPlayer("Vorderansicht – Kamera 1", preview, content);
    sidePlayer = new DanceVideoPlayer("Seitenansicht – Kamera 2", preview, content);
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
    frontPlayer->setVideo(front);
    sidePlayer->setVideo(side);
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
        frontPlayer->refreshPreview(assetId);
        sidePlayer->refreshPreview(assetId);
    });
    return {};
}

void DanceView::hideEvent(QHideEvent *event) {
    frontPlayer->pause();
    sidePlayer->pause();
    QWidget::hideEvent(event);
}
