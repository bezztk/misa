#include "DanceView.h"

#include "../api/ApiClient.h"
#include "Theme.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QAudioOutput>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMediaPlayer>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QToolButton>
#include <QVideoWidget>

#include <utility>

namespace {
constexpr int thumbnailRole = Qt::UserRole + 1;
constexpr int preferredTileWidth = 216;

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

class DanceGrid final : public QListWidget {
public:
    explicit DanceGrid(QWidget *parent) : QListWidget(parent) {
        setViewMode(QListView::IconMode);
        setFlow(QListView::LeftToRight);
        setWrapping(true);
        setResizeMode(QListView::Adjust);
        setMovement(QListView::Static);
        setUniformItemSizes(true);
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
        setGridSize(QSize(cellWidth, cellWidth + fontMetrics().lineSpacing() * 2 + Theme::metric("spaceSm")));
    }
};

class DanceTile final : public QStyledItemDelegate {
public:
    DanceTile(QListWidget &grid, std::function<QPixmap(int)> preview)
        : QStyledItemDelegate(&grid), grid(grid), preview(std::move(preview)) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return grid.gridSize();
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const int gap = Theme::metric("spaceSm");
        const int side = qMax(1, option.rect.width() - gap);
        const QRect square(option.rect.topLeft(), QSize(side, side));
        const auto pixmap = preview(index.data(thumbnailRole).toInt());
        painter->save();
        painter->setClipRect(option.rect);
        painter->fillRect(square, Theme::color("surfaceInput"));
        if (!pixmap.isNull()) {
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            painter->drawPixmap(square, pixmap);
        }
        if (option.state.testFlag(QStyle::State_Selected) || option.state.testFlag(QStyle::State_HasFocus)) {
            painter->setPen(Theme::color("borderFocus"));
            painter->drawRect(square.adjusted(0, 0, -1, -1));
        }
        painter->setFont(option.font);
        painter->setPen(Theme::color("textPrimary"));
        const QRect title(square.left(), square.bottom() + 1 + gap, side,
                          option.fontMetrics.lineSpacing() * 2);
        painter->drawText(title, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, index.data().toString());
        painter->restore();
    }

private:
    QListWidget &grid;
    std::function<QPixmap(int)> preview;
};

class TempoTabs final : public QTabBar {
public:
    explicit TempoTabs(QWidget *parent) : QTabBar(parent) {
        setExpanding(true);
        setUsesScrollButtons(false);
        setDrawBase(false);
        setAccessibleName("Tempo in BPM");
        setStyleSheet(Theme::style(R"(
            QTabBar::tab {
                color: ${textSecondary};
                padding: ${spaceSm}px 0;
                border-bottom: ${borderWidth}px solid ${borderSubtle};
            }
            QTabBar::tab:hover, QTabBar::tab:selected { color: ${textPrimary}; }
            QTabBar::tab:selected { border-bottom-color: ${borderFocus}; }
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

class DanceVideoSurface final : public QVideoWidget {
public:
    explicit DanceVideoSurface(QWidget *parent) : QVideoWidget(parent) {
        setAspectRatioMode(Qt::KeepAspectRatio);
        QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        policy.setHeightForWidth(true);
        setSizePolicy(policy);
    }

    void setVideoSize(const QSize &size) {
        videoSize = size;
        updateGeometry();
    }
    QSize sizeHint() const override { return {320, heightForWidth(320)}; }
    QSize minimumSizeHint() const override { return {0, 0}; }
    int heightForWidth(int width) const override {
        return videoSize.width() > 0 ? qRound(width * double(videoSize.height()) / videoSize.width()) : 0;
    }

private:
    QSize videoSize;
};
}

class DanceVideoPlayer final : public QWidget {
public:
    DanceVideoPlayer(const QString &title, QWidget *parent)
        : QWidget(parent), surface(new DanceVideoSurface(this)),
          player(new QMediaPlayer(this)), play(new QPushButton(this)), seek(new QSlider(Qt::Horizontal, this)),
          time(new QLabel(this)), status(notice(this)) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(Theme::metric("spaceSm"));
        auto *heading = new QLabel(title, this);
        auto font = heading->font();
        font.setBold(true);
        heading->setFont(font);
        layout->addWidget(heading);
        layout->addWidget(surface);
        layout->addWidget(status);
        auto *controls = new QHBoxLayout;
        controls->addWidget(play);
        controls->addWidget(seek, 1);
        controls->addWidget(time);
        layout->addLayout(controls);

        seek->setAccessibleName(title + " – Wiedergabeposition");
        seek->setRange(0, 1000);
        player->setAudioOutput(new QAudioOutput(this));
        player->setVideoOutput(surface);
        connect(play, &QPushButton::clicked, this, [this] {
            if (player->isPlaying()) player->pause();
            else player->play();
        });
        connect(player, &QMediaPlayer::playingChanged, this, &DanceVideoPlayer::updateButton);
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
        status->hide();
        seek->setEnabled(false);
        updateButton(false);
        if (!video) {
            hide();
            return;
        }
        durationMs = video->durationMs;
        surface->setVideoSize(video->size);
        updateTime();
        play->setEnabled(true);
        show();
        player->setSource(ApiClient::mediaAssetUrl(video->assetId));
    }

    void pause() { player->pause(); }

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

    DanceVideoSurface *surface;
    QMediaPlayer *player;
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
    sidebar->setFixedWidth(172);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(0, 0, 0, 0);
    genres = new QListWidget(sidebar);
    genres->setAccessibleName("Tanzgenres");
    genres->setFrameShape(QFrame::NoFrame);
    genres->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    genres->setStyleSheet(Theme::style(Theme::navigationList));
    auto *all = new QListWidgetItem("Alle Genres", genres);
    all->setData(Qt::UserRole, 0);
    genres->setCurrentItem(all);
    sidebarLayout->addWidget(genres, 1);
    genreNotice = notice(sidebar);
    sidebarLayout->addWidget(genreNotice);
    layout->addWidget(sidebar);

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
    detail->setMinimumWidth(260);
    detail->setWidgetResizable(true);
    detail->setFrameShape(QFrame::NoFrame);
    detail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detail->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    auto *content = new QWidget(detail);
    auto *detailLayout = new QVBoxLayout(content);
    detailLayout->setContentsMargins(gap, 0, gap, gap);
    detailLayout->setSpacing(gap);
    tabs = new TempoTabs(content);
    detailLayout->addWidget(tabs);

    auto *header = new QHBoxLayout;
    danceName = new QLabel(content);
    danceName->setTextFormat(Qt::PlainText);
    danceName->setWordWrap(true);
    auto font = danceName->font();
    font.setBold(true);
    font.setPixelSize(Theme::metric("fontHeading"));
    danceName->setFont(font);
    header->addWidget(danceName, 1);
    tempoLabel = new QLabel(content);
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
    frontPlayer = new DanceVideoPlayer("Vorderansicht – Kamera 1", content);
    sidePlayer = new DanceVideoPlayer("Seitenansicht – Kamera 2", content);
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
    });
    return {};
}

void DanceView::hideEvent(QHideEvent *event) {
    frontPlayer->pause();
    sidePlayer->pause();
    QWidget::hideEvent(event);
}
