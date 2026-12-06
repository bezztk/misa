#include "MusicView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "Theme.h"
#include "TrackInformationDialog.h"
#include "TrackResearchUi.h"
#include "resources/Icons.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QRandomGenerator>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int trackIdRole = Qt::UserRole;
constexpr int trackRowHeight = 56;
constexpr int trackRowInset = 8;
constexpr int trackThumbnailSize = trackRowHeight - 2 * trackRowInset;
constexpr int allResearchTasks = -2;
constexpr int anyResearchTask = -1;
constexpr int uncertainGenreRatingId = 1;
constexpr int partiallyCertainGenreRatingId = 2;

enum TrackRole {
    TrackChannelRole = Qt::UserRole + 1,
    TrackGenresRole,
    TrackDurationRole,
    TrackRatingRole,
    TrackRatingIdRole,
    TrackTaskTagsRole,
};

struct TrackTaskTag {
    QString label;
    QColor color;
};

using TrackTaskTags = QList<TrackTaskTag>;

class TrackListWidget final : public QListWidget {
public:
    using QListWidget::QListWidget;

protected:
    void resizeEvent(QResizeEvent *event) override {
        QListWidget::resizeEvent(event);
        if (event->size().width() != event->oldSize().width()) {
            scheduleDelayedItemsLayout();
        }
    }
};

QString formatPlaybackTime(const qint64 milliseconds) {
    const qint64 seconds = milliseconds / 1000;
    return QString("%1:%2").arg(seconds / 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
}

QString formatTrackGenres(QStringList genres) {
    if (genres.size() < 2) {
        return genres.value(0);
    }
    const QString last = genres.takeLast();
    return genres.join(", ") + " and " + last;
}

QColor trackRatingColor(const int ratingId) {
    switch (ratingId) {
        case 1: return Theme::color("trackRatingAverage");
        case 2: return Theme::color("trackRatingWorthListening");
        case 3: return Theme::color("trackRatingOutstanding");
        default: return Theme::color("textSecondary");
    }
}

bool matchesResearchFilter(const TrackResearchTasks &tasks, const int filter) {
    if (filter == allResearchTasks) {
        return true;
    }
    if (filter == anyResearchTask) {
        return std::ranges::any_of(trackResearchTaskOptions, [&tasks](const auto &option) {
            return tasks.*option.enabled;
        });
    }
    return tasks.*trackResearchTaskOptions[filter].enabled;
}

QFont trackDetailFont(QFont font) {
    font.setPixelSize(Theme::metric("fontCaption"));
    return font;
}

int trackTextOffset() {
    return Theme::metric("spaceXl") + trackThumbnailSize + Theme::metric("spaceMd");
}

int layoutTaskTags(const TrackTaskTags &tags, const QFontMetrics &metrics, const QRect &area,
                   QPainter *painter = nullptr) {
    if (tags.isEmpty() || area.width() <= 0) {
        return 0;
    }
    const int gap = Theme::metric("spaceXs");
    const int inset = Theme::metric("spaceSm");
    const int height = metrics.height() + 2 * gap;
    int x = 0;
    int y = 0;
    for (const auto &[label, color] : tags) {
        const int width = qMin(area.width(), metrics.horizontalAdvance(label) + 2 * inset);
        if (x + width > area.width()) {
            x = 0;
            y += height + gap;
        }
        if (painter) {
            const QRect tag(area.topLeft() + QPoint(x, y), QSize(width, height));
            const int radius = Theme::metric("radiusLg");
            painter->setPen(Qt::NoPen);
            auto background = color;
            background.setAlpha(38);
            painter->setBrush(background);
            painter->drawRoundedRect(tag, radius, radius);
            painter->setPen(color);
            painter->drawText(tag.adjusted(inset, 0, -inset, 0), Qt::AlignVCenter | Qt::TextSingleLine,
                metrics.elidedText(label, Qt::ElideRight, qMax(0, width - 2 * inset)));
        }
        x += width + gap;
    }
    return y + height;
}

class TrackRowDelegate final : public QStyledItemDelegate {
public:
    explicit TrackRowDelegate(QListWidget *list) : QStyledItemDelegate(list), list(*list) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const auto tags = index.data(TrackTaskTagsRole).value<TrackTaskTags>();
        const int width = list.viewport()->width() - trackTextOffset() - Theme::metric("spaceMd");
        const int tagHeight = layoutTaskTags(tags, QFontMetrics(trackDetailFont(option.font)), QRect(0, 0, width, 0));
        return {0, tagHeight > 0 ? trackRowHeight + Theme::metric("spaceXs") + tagHeight : trackRowHeight};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        paintListItemState(*painter, option.rect, option, false);

        const int leftMargin = Theme::metric("spaceXl");
        const int rightMargin = Theme::metric("spaceMd");
        const int gap = Theme::metric("spaceMd");
        const QRect bounds(option.rect.x() + leftMargin, option.rect.y() + trackRowInset,
                           option.rect.width() - leftMargin - rightMargin, trackThumbnailSize);
        const int lineHeight = bounds.height() / 2;
        const QRect thumbnailRect(bounds.topLeft(), QSize(trackThumbnailSize, trackThumbnailSize));
        if (const auto thumbnail = index.data(Qt::DecorationRole).value<QPixmap>(); !thumbnail.isNull()) {
            painter->save();
            QPainterPath clip;
            const int radius = Theme::metric("radiusMd");
            clip.addRoundedRect(thumbnailRect, radius, radius);
            painter->setClipPath(clip, Qt::IntersectClip);
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            painter->drawPixmap(thumbnailRect, thumbnail);
            painter->restore();
        }

        const auto detailFont = trackDetailFont(option.font);
        const QFontMetrics detailMetrics(detailFont);
        const QString duration = index.data(TrackDurationRole).toString();
        const QString rating = index.data(TrackRatingRole).toString();
        constexpr int detailsWidth = 120;
        const int detailsLeft = bounds.right() + 1 - detailsWidth;
        const QRect durationRect(detailsLeft, bounds.top(), detailsWidth, lineHeight);
        const QRect ratingRect = durationRect.translated(0, lineHeight);
        painter->setFont(detailFont);
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(durationRect, Qt::AlignCenter | Qt::TextSingleLine, duration);
        auto ratingFont = detailFont;
        ratingFont.setPixelSize(Theme::metric("fontBody"));
        painter->setFont(ratingFont);
        painter->setPen(trackRatingColor(index.data(TrackRatingIdRole).toInt()));
        painter->drawText(ratingRect, Qt::AlignCenter | Qt::TextSingleLine, rating);

        const int textLeft = option.rect.x() + trackTextOffset();
        const int textWidth = qMax(0, detailsLeft - gap - textLeft);
        const QRect titleRect(textLeft, bounds.top(), textWidth, lineHeight);
        const QRect metadataRect = titleRect.translated(0, lineHeight);
        const auto textFlags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine;
        const QString channel = index.data(TrackChannelRole).toString();
        const QString genres = index.data(TrackGenresRole).toString();
        const QString channelPrefix = channel.isEmpty() ? QString{} : channel + " · ";
        const int prefixWidth = detailMetrics.horizontalAdvance(channelPrefix);
        const int genreWidth = textWidth - prefixWidth;
        painter->setFont(detailFont);
        painter->setPen(Theme::color("textSecondary"));
        if (!genres.isEmpty() && genreWidth > detailMetrics.horizontalAdvance(QChar(u'…'))) {
            painter->drawText(metadataRect, textFlags, channelPrefix);
            painter->setPen(Theme::color("trackGenreText"));
            const QRect genreRect(textLeft + prefixWidth, metadataRect.top(), genreWidth, lineHeight);
            painter->drawText(genreRect, textFlags, detailMetrics.elidedText(genres, Qt::ElideRight, genreWidth));
        } else {
            painter->drawText(metadataRect, textFlags, detailMetrics.elidedText(channel, Qt::ElideRight, textWidth));
        }
        auto titleFont = option.font;
        titleFont.setPixelSize(Theme::metric("fontTitle"));
        titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(titleFont);
        painter->setPen(option.palette.text().color());
        painter->drawText(titleRect, textFlags,
            QFontMetrics(titleFont).elidedText(index.data().toString(), Qt::ElideRight, textWidth));

        painter->setFont(detailFont);
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect tagsRect(textLeft, bounds.bottom() + 1 + Theme::metric("spaceXs"), bounds.right() + 1 - textLeft, 0);
        layoutTaskTags(index.data(TrackTaskTagsRole).value<TrackTaskTags>(), detailMetrics, tagsRect, painter);

        if (index.row() + 1 < index.model()->rowCount()) {
            const int bottom = option.rect.bottom();
            painter->setPen(Theme::color("borderSubtle"));
            painter->drawLine(option.rect.left(), bottom, option.rect.right(), bottom);
        }
        painter->restore();
    }

private:
    const QListWidget &list;
};

class MusicImportDialog final : public QDialog {
public:
    explicit MusicImportDialog(ApiClient &apiClient, QWidget *parent)
        : QDialog(parent), apiClient(apiClient) {
        setWindowTitle("Titel importieren");
        setWindowModality(Qt::ApplicationModal);
        auto *form = new QFormLayout(this);

        urlField = new QLineEdit(this);
        urlField->setPlaceholderText("https://www.youtube.com/…");
        urlField->setClearButtonEnabled(true);
        form->addRow("&YouTube-Link", urlField);

        activity = new QWidget(this);
        auto *activityLayout = new QHBoxLayout(activity);
        activityLayout->setContentsMargins(0, 0, 0, 0);
        auto *slider = new QSlider(Qt::Horizontal, activity);
        slider->setRange(0, 100);
        slider->setFocusPolicy(Qt::NoFocus);
        slider->setAttribute(Qt::WA_TransparentForMouseEvents);
        slider->setAccessibleName("Download läuft");
        activityLayout->addWidget(slider, 1);
        elapsedLabel = new QLabel(activity);
        activityLayout->addWidget(elapsedLabel);
        activity->hide();
        form->addRow(activity);

        animation = new QPropertyAnimation(slider, "value", this);
        animation->setDuration(1800);
        animation->setLoopCount(-1);
        animation->setKeyValueAt(0.0, slider->minimum());
        animation->setKeyValueAt(0.5, slider->maximum());
        animation->setKeyValueAt(1.0, slider->minimum());
        connect(&timer, &QTimer::timeout, this, &MusicImportDialog::updateElapsed);

        errorLabel = new QLabel(this);
        errorLabel->setWordWrap(true);
        errorLabel->hide();
        form->addRow(errorLabel);

        auto *buttons = new QDialogButtonBox(this);
        cancelButton = buttons->addButton("Abbrechen", QDialogButtonBox::RejectRole);
        cancelButton->setAutoDefault(false);
        importButton = buttons->addButton("Importieren", QDialogButtonBox::AcceptRole);
        importButton->setAutoDefault(false);
        connect(cancelButton, &QPushButton::clicked, this, &MusicImportDialog::reject);
        connect(importButton, &QPushButton::clicked, this, &MusicImportDialog::startImport);
        connect(urlField, &QLineEdit::returnPressed, this, &MusicImportDialog::startImport);
        connect(urlField, &QLineEdit::textChanged, this, &MusicImportDialog::updateControls);

        prepareFormDialog(*this, *buttons);
        updateControls();
        urlField->setFocus();
    }

    void reject() override {
        if (!importing) {
            QDialog::reject();
        }
    }

protected:
    void closeEvent(QCloseEvent *event) override {
        if (importing) {
            event->ignore();
            return;
        }
        QDialog::closeEvent(event);
    }

private:
    void startImport() {
        const QString url = urlField->text().trimmed();
        if (importing || url.isEmpty()) {
            return;
        }

        importing = true;
        updateControls();
        errorLabel->hide();
        stopwatch.start();
        updateElapsed();
        activity->show();
        animation->start();
        timer.start(1000);

        apiClient.importMusic(url, *this, [this](const QString &error) {
            timer.stop();
            animation->stop();
            importing = false;
            if (error.isEmpty()) {
                accept();
                return;
            }
            activity->hide();
            errorLabel->setText(error);
            errorLabel->show();
            updateControls();
            urlField->setFocus();
        });
    }

    void updateElapsed() {
        elapsedLabel->setText(QString("%1 s").arg(stopwatch.elapsed() / 1000));
    }

    void updateControls() {
        urlField->setEnabled(!importing);
        cancelButton->setEnabled(!importing);
        importButton->setEnabled(!importing && !urlField->text().trimmed().isEmpty());
    }

    ApiClient &apiClient;
    QLineEdit *urlField;
    QWidget *activity;
    QLabel *elapsedLabel;
    QLabel *errorLabel;
    QPushButton *cancelButton;
    QPushButton *importButton;
    QPropertyAnimation *animation;
    QTimer timer;
    QElapsedTimer stopwatch;
    bool importing = false;
};
}

MusicView::MusicView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient), list(new TrackListWidget(this)) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *toolbar = new QHBoxLayout;
    layout->addLayout(toolbar);
    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
    toolbar->setContentsMargins(horizontal, vertical, horizontal, vertical);
    toolbar->setSpacing(vertical);
    search = addSearchField(*toolbar, "Titel suchen");
    ratingFilter = addFilterComboBox(*toolbar, "Bewertung");
    ratingFilter->addItem("Alle Bewertungen");
    ratingFilter->addItem("Keine Bewertung", 0);
    researchFilter = addFilterComboBox(*toolbar, "Rechercheaufgaben filtern");
    researchFilter->addItem("Recherche: Alle Titel", allResearchTasks);
    researchFilter->addItem("Mit Rechercheaufgabe", anyResearchTask);
    for (size_t index = 0; index < trackResearchTaskOptions.size(); ++index) {
        researchFilter->addItem(trackResearchTaskOptions[index].label, static_cast<int>(index));
    }

    list->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setAccessibleName("Musiktitel");
    list->setMouseTracking(true);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setResizeMode(QListView::Adjust);
    list->setItemDelegate(new TrackRowDelegate(list));
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(list, 1);
    layout->addWidget(createPlayerBar());

    playbackClockEpoch = QDateTime::currentDateTimeUtc();
    playbackClock.start();
    playbackSyncTimer.setInterval(20000);
    connect(&playbackSyncTimer, &QTimer::timeout, this, [this] {
        syncPlaybackSegment(player.position(), false);
    });

    player.setAudioOutput(&audioOutput);
    connect(&player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState state) {
        if (state == QMediaPlayer::PlayingState) {
            startPlaybackSegment();
        } else if (state == QMediaPlayer::PausedState) {
            syncPlaybackSegment(player.position(), true);
        }
        updatePlayerControls();
    });
    connect(&player, &QMediaPlayer::positionChanged, this, &MusicView::updateTimeline);
    connect(&player, &QMediaPlayer::durationChanged, this, &MusicView::updateTimeline);
    connect(&player, &QMediaPlayer::seekableChanged, this, &MusicView::updateTimeline);
    connect(&player, &QMediaPlayer::errorOccurred, this, [this] {
        finishPlaybackSession(false);
        updateTimeline();
        if (audioBuffer.isOpen()) {
            trackTitle->setText("Titel konnte nicht abgespielt werden.");
        }
    });
    connect(&player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia) {
            // Seeking directly to the end leaves no segment playing.
            finishPlaybackSession(hasPlaybackSegment);
            updatePlayerControls();
            updateTimeline();
            const quint64 revision = audioRevision;
            QTimer::singleShot(0, this, [this, revision] {
                if (revision == audioRevision && player.mediaStatus() == QMediaPlayer::EndOfMedia) {
                    playAdjacentTrack(1);
                }
            });
        }
    });
    connect(list, &QListWidget::itemActivated, this, [this](const QListWidgetItem *item) {
        playTrack(*item);
    });
    connect(list, &QListWidget::customContextMenuRequested, this, &MusicView::showTrackMenu);
    connect(search, &QLineEdit::textChanged, this, [this] { renderTracks(); });
    connect(ratingFilter, &QComboBox::currentIndexChanged, this, [this] { renderTracks(); });
    connect(researchFilter, &QComboBox::currentIndexChanged, this, [this] { renderTracks(); });

    connect(&apiClient, &ApiClient::musicChanged, this, &MusicView::refresh);
    apiClient.getMusicRatings(*this, [this](const std::vector<TrackOption> &ratings) {
        for (const auto &rating : ratings) {
            ratingFilter->addItem(rating.title, rating.id);
        }
        renderTracks();
    });
    updatePlayerControls();
    updateTimeline();
}

QWidget *MusicView::createPlayerBar() {
    auto *bar = new QFrame(this);
    bar->setObjectName("musicPlayerBar");
    bar->setStyleSheet(Theme::style(R"(
        QFrame#musicPlayerBar {
            background: ${surfaceRaised};
            border-top: ${borderWidth}px solid ${borderSubtle};
        }
        QFrame#musicPlayerBar QToolButton {
            background: transparent;
            border: ${borderWidth}px solid transparent;
            border-radius: ${radiusMd}px;
            padding: 0;
        }
        QFrame#musicPlayerBar QToolButton:hover:enabled { background: ${stateHover}; }
        QFrame#musicPlayerBar QToolButton:pressed { background: ${statePressed}; }
        QFrame#musicPlayerBar QToolButton:focus { border-color: ${borderFocus}; }
        QSlider#musicPositionSlider::groove:horizontal {
            background: ${borderSubtle};
            height: 2px;
        }
        QSlider#musicPositionSlider::sub-page:horizontal { background: ${primaryAction}; }
        QSlider#musicPositionSlider::handle:horizontal {
            background: ${textPrimary};
            width: 8px;
            margin: -3px 0;
            border-radius: 4px;
        }
        QSlider#musicPositionSlider::handle:horizontal:disabled { background: ${borderControl}; }
    )"));
    auto *layout = new QVBoxLayout(bar);
    const int horizontalPadding = Theme::metric("spaceXl");
    const int verticalPadding = Theme::metric("spaceLg");
    layout->setContentsMargins(horizontalPadding, verticalPadding, horizontalPadding, verticalPadding);
    layout->setSpacing(14);

    auto *timeline = new QHBoxLayout;
    timeline->setSpacing(Theme::metric("spaceMd"));
    positionSlider = new QSlider(Qt::Horizontal, bar);
    positionSlider->setObjectName("musicPositionSlider");
    positionSlider->setAccessibleName("Wiedergabeposition");
    positionSlider->setMinimumHeight(20);
    positionSlider->setRange(0, 0);
    positionSlider->setTracking(false);
    timeline->addWidget(positionSlider, 1);
    trackTime = new QLabel(bar);
    trackTime->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    trackTime->setStyleSheet(Theme::style("color: ${textSecondary};"));
    auto timeFont = trackTime->font();
    timeFont.setPixelSize(Theme::metric("fontCaption"));
    trackTime->setFont(timeFont);
    timeline->addWidget(trackTime);
    layout->addLayout(timeline);

    auto *controls = new QGridLayout;
    auto *transport = new QWidget(bar);
    auto *buttons = new QHBoxLayout(transport);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(Theme::metric("spaceSm"));
    const auto addButton = [](QHBoxLayout &row, const QString &label, const int iconSize) {
        auto *button = new QToolButton(row.parentWidget());
        button->setAccessibleName(label);
        button->setToolTip(label);
        button->setFixedSize(32, 32);
        button->setIconSize(QSize(iconSize, iconSize));
        row.addWidget(button);
        return button;
    };
    previousButton = addButton(*buttons, "Vorheriger Titel", 20);
    previousButton->setIcon(Icons::get(Icons::PlayPrevious));
    playButton = addButton(*buttons, "Abspielen", 22);
    nextButton = addButton(*buttons, "Nächster Titel", 20);
    nextButton->setIcon(Icons::get(Icons::PlayNext));
    controls->addWidget(transport, 0, 0, Qt::AlignLeft);

    trackTitle = new QLabel(bar);
    trackTitle->setTextFormat(Qt::PlainText);
    trackTitle->setAlignment(Qt::AlignCenter);
    trackTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto titleFont = trackTitle->font();
    titleFont.setPixelSize(Theme::metric("fontBody"));
    trackTitle->setFont(titleFont);
    controls->addWidget(trackTitle, 0, 1);
    controls->setColumnStretch(1, 1);

    auto *options = new QWidget(bar);
    auto *optionButtons = new QHBoxLayout(options);
    optionButtons->setContentsMargins(0, 0, 0, 0);
    optionButtons->setSpacing(Theme::metric("spaceSm"));
    auto *volumeButton = addButton(*optionButtons, "Lautstärke", 18);
    volumeButton->setIcon(Icons::get(Icons::Volume));
    shuffleButton = addButton(*optionButtons, "Zufallswiedergabe", 18);
    shuffleButton->setCheckable(true);
    shuffleButton->setIcon(Icons::get(Icons::Shuffle));
    controls->addWidget(options, 0, 2, Qt::AlignRight);
    const int sideWidth = qMax(transport->sizeHint().width(), options->sizeHint().width());
    controls->setColumnMinimumWidth(0, sideWidth);
    controls->setColumnMinimumWidth(2, sideWidth);
    layout->addLayout(controls);

    auto *volumePopup = new QFrame(volumeButton, Qt::Popup | Qt::FramelessWindowHint);
    volumePopup->setObjectName("musicVolumePopup");
    volumePopup->setStyleSheet(Theme::style(R"(
        QFrame#musicVolumePopup {
            background: ${surfaceRaised};
            border: ${borderWidth}px solid ${borderControl};
        }
    )"));
    auto *volumeLayout = new QVBoxLayout(volumePopup);
    const int padding = Theme::metric("spaceSm");
    volumeLayout->setContentsMargins(padding, padding, padding, padding);
    auto *volumeSlider = new QSlider(Qt::Vertical, volumePopup);
    volumeSlider->setAccessibleName("Lautstärke");
    volumeSlider->setFixedHeight(110);
    volumeSlider->setRange(0, 100);
    volumeSlider->setValue(qRound(audioOutput.volume() * 100));
    volumeLayout->addWidget(volumeSlider);

    connect(volumeButton, &QToolButton::clicked, this, [volumeButton, volumePopup, volumeSlider] {
        volumePopup->adjustSize();
        volumePopup->move(volumeButton->mapToGlobal(QPoint(
            (volumeButton->width() - volumePopup->width()) / 2, -volumePopup->height())));
        volumePopup->setAttribute(Qt::WA_NoMouseReplay);
        volumePopup->show();
        volumeSlider->setFocus(Qt::PopupFocusReason);
    });
    connect(volumeSlider, &QSlider::valueChanged, this, [this](const int volume) {
        audioOutput.setVolume(volume / 100.0f);
    });
    connect(shuffleButton, &QToolButton::toggled, this, [this](const bool enabled) {
        shuffleButton->setIcon(enabled ? Icons::get(Icons::Shuffle, Theme::color("accent")) : Icons::get(Icons::Shuffle));
        if (enabled) {
            shuffledTrackIds = sortedTrackIds;
            std::shuffle(shuffledTrackIds.begin(), shuffledTrackIds.end(), *QRandomGenerator::global());
        }
        renderTracks(true);
        list->scrollToTop();
    });
    connect(previousButton, &QToolButton::clicked, this, [this] { playAdjacentTrack(-1); });
    connect(playButton, &QToolButton::clicked, this, &MusicView::togglePlayback);
    connect(nextButton, &QToolButton::clicked, this, [this] { playAdjacentTrack(1); });
    connect(positionSlider, &QSlider::sliderMoved, this, [this](const int seconds) {
        showTime(qint64(seconds) * 1000);
    });
    connect(positionSlider, &QSlider::valueChanged, this, [this](const int seconds) {
        seekPlayback(qint64(seconds) * 1000);
    });
    return bar;
}

void MusicView::playTrack(const QListWidgetItem &item) {
    clearPlayback();
    const quint64 revision = audioRevision;

    currentTrackId = item.data(trackIdRole).toInt();
    startPlaybackSession();
    list->setCurrentRow(list->row(&item));
    trackTitle->setText(item.text());
    trackTitle->setToolTip(item.text());
    audioRequest = apiClient.getTrackAudio(currentTrackId, *this, [this, revision](QByteArray bytes) {
        if (revision != audioRevision) {
            return;
        }
        audioRequest.clear();
        if (bytes.isEmpty()) {
            finishPlaybackSession(false);
            trackTitle->setText("Titel konnte nicht geladen werden.");
        } else {
            audioBuffer.buffer() = std::move(bytes);
            audioBuffer.open(QIODevice::ReadOnly);
            player.setSourceDevice(&audioBuffer, QUrl("track.m4a"));
            player.play();
        }
        updatePlayerControls();
    });
    updatePlayerControls();
    updateTimeline();
}

void MusicView::prepareToClose() {
    setEnabled(false);
    clearPlayback();
}

void MusicView::clearPlayback() {
    finishPlaybackSession(false);
    ++audioRevision;
    if (auto *reply = audioRequest.data()) {
        audioRequest.clear();
        reply->abort();
    }
    currentTrackId = 0;
    player.setSource({});
    audioBuffer.close();
    audioBuffer.buffer().clear();
    trackTitle->clear();
    trackTitle->setToolTip({});
    updatePlayerControls();
    updateTimeline();
}

void MusicView::seekPlayback(const qint64 position) {
    if (!player.isSeekable() || !hasPlaybackSession || position == player.position()) {
        return;
    }
    syncPlaybackSegment(player.position(), true);
    player.setPosition(position);
    if (player.isPlaying()) {
        startPlaybackSegment();
    }
}

QString MusicView::playbackTimestamp() const {
    return playbackClockEpoch.addMSecs(playbackClock.elapsed()).toString(Qt::ISODateWithMs);
}

void MusicView::startPlaybackSession() {
    hasPlaybackSession = true;
    apiClient.logPlayback({
        {"event", "session_started"},
        {"track_id", currentTrackId},
        {"started_at", playbackTimestamp()},
    });
}

void MusicView::startPlaybackSegment() {
    if (!hasPlaybackSession || hasPlaybackSegment) {
        return;
    }
    const qint64 position = player.position();
    if (player.duration() > 0 && position >= player.duration()) {
        return;
    }
    hasPlaybackSegment = true;
    lastPlaybackPosition = position;
    apiClient.logPlayback({
        {"event", "segment_started"},
        {"started_at", playbackTimestamp()},
        {"start_position_ms", lastPlaybackPosition},
    });
    playbackSyncTimer.start();
}

void MusicView::syncPlaybackSegment(const qint64 position, const bool ended) {
    if (!hasPlaybackSegment) {
        return;
    }
    lastPlaybackPosition = qMax(lastPlaybackPosition, position);
    apiClient.logPlayback({
        {"event", "segment_updated"},
        {"observed_at", playbackTimestamp()},
        {"end_position_ms", lastPlaybackPosition},
        {"ended", ended},
    });
    if (ended) {
        playbackSyncTimer.stop();
        hasPlaybackSegment = false;
    }
}

void MusicView::finishPlaybackSession(const bool isCompleted) {
    if (!hasPlaybackSession) {
        return;
    }
    syncPlaybackSegment(isCompleted ? player.duration() : player.position(), true);
    apiClient.logPlayback({
        {"event", "session_ended"},
        {"ended_at", playbackTimestamp()},
        {"is_completed", isCompleted},
    });
    hasPlaybackSession = false;
}

void MusicView::showTrackMenu(const QPoint &position) {
    const auto *item = list->itemAt(position);
    if (!item) {
        return;
    }
    const int id = item->data(trackIdRole).toInt();
    const QString title = item->text();
    QMenu menu(this);
    auto *playNext = menu.addAction("Als Nächstes abspielen");
    auto *moveUp = menu.addAction("Nach oben");
    auto *moveDown = menu.addAction("Nach unten");
    auto *removeFromQueue = menu.addAction("Aus Warteschlange entfernen");
    const auto index = playbackOrder.indexOf(id);
    const bool canEditOrder = id != activeTrackId();
    playNext->setEnabled(canEditOrder);
    moveUp->setEnabled(canEditOrder && index > 0);
    moveDown->setEnabled(canEditOrder && index + 1 < playbackOrder.size());
    removeFromQueue->setEnabled(canEditOrder);
    menu.addSeparator();
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");
    const auto *action = menu.exec(list->viewport()->mapToGlobal(position));
    if (action == edit) {
        openTrackInformation(id);
    } else if (action == remove) {
        QMessageBox confirm(QMessageBox::Question, "Track löschen",
            QString("„%1“ und die zugehörige Audiodatei löschen?").arg(title),
            QMessageBox::Yes | QMessageBox::No, window());
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::No);
        if (confirm.exec() == QMessageBox::Yes) {
            apiClient.deleteTrack(id, [view = QPointer(this), id](const bool deleted) {
                if (view && deleted && view->currentTrackId == id) {
                    view->clearPlayback();
                }
            });
        }
    } else if (action && visibleTracks.contains(id) && id != activeTrackId()) {
        const auto queueIndex = playbackOrder.indexOf(id);
        if (action == playNext) {
            playbackOrder.removeAt(queueIndex);
            playbackOrder.insert(playbackOrder.indexOf(activeTrackId()) + 1, id);
        } else if (action == moveUp && queueIndex > 0) {
            playbackOrder.move(queueIndex, queueIndex - 1);
        } else if (action == moveDown && queueIndex + 1 < playbackOrder.size()) {
            playbackOrder.move(queueIndex, queueIndex + 1);
        } else if (action == removeFromQueue) {
            playbackOrder.removeAt(queueIndex);
        }
        renderPlaybackOrder();
        if (auto *moved = visibleTracks.value(id)) {
            list->scrollToItem(moved);
        }
    }
}

void MusicView::openTrackInformation(const int id) {
    const quint64 revision = ++trackDetailsRevision;
    apiClient.getTrackDetails(id, *this, [this, id, revision](const TrackEditDetails &details) {
        if (revision != trackDetailsRevision) {
            return;
        }

        auto *dialog = new TrackInformationDialog(apiClient, id, details, this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->open();
    });
}

void MusicView::togglePlayback() {
    if (player.isPlaying()) {
        player.pause();
    } else if (player.playbackState() == QMediaPlayer::PausedState) {
        player.play();
    } else if (player.mediaStatus() == QMediaPlayer::EndOfMedia) {
        startPlaybackSession();
        player.play();
        updateTimeline();
    } else if (!playbackOrder.isEmpty()) {
        playTrack(*visibleTracks.value(playbackOrder.first()));
    }
}

void MusicView::playAdjacentTrack(const int offset) {
    const auto index = playbackOrder.indexOf(currentTrackId) + offset;
    if (index >= 0 && index < playbackOrder.size()) {
        playTrack(*visibleTracks.value(playbackOrder.at(index)));
    }
}

int MusicView::activeTrackId() const {
    return audioRequest || player.playbackState() != QMediaPlayer::StoppedState ? currentTrackId : 0;
}

void MusicView::updatePlayerControls() {
    const auto index = playbackOrder.indexOf(currentTrackId);
    previousButton->setEnabled(index > 0);
    nextButton->setEnabled(currentTrackId != 0 && index + 1 < playbackOrder.size());
    const bool playing = player.isPlaying();
    playButton->setEnabled(!audioRequest && (playing || player.playbackState() == QMediaPlayer::PausedState
        || player.mediaStatus() == QMediaPlayer::EndOfMedia || !playbackOrder.isEmpty()));
    const QString label = playing ? "Pausieren" : "Abspielen";
    playButton->setIcon(Icons::get(playing ? Icons::Pause : Icons::Play));
    playButton->setAccessibleName(label);
    playButton->setToolTip(label);
}

void MusicView::updateTimeline() {
    const QSignalBlocker blocker(positionSlider);
    positionSlider->setMaximum(static_cast<int>(player.duration() / 1000));
    positionSlider->setEnabled(hasPlaybackSession && player.isSeekable() && player.duration() > 0);
    if (!positionSlider->isSliderDown()) {
        positionSlider->setValue(static_cast<int>(player.position() / 1000));
        showTime(player.position());
    }
}

void MusicView::showTime(const qint64 position) {
    trackTime->setText(formatPlaybackTime(position) + " / " + formatPlaybackTime(player.duration()));
}

void MusicView::renderTracks(const bool resetPlaybackOrder) {
    const QString query = search->text().trimmed();
    const QVariant rating = ratingFilter->currentData();
    const int research = researchFilter->currentData().toInt();
    QList<int> matches;
    const auto &trackOrder = shuffleButton->isChecked() ? shuffledTrackIds : sortedTrackIds;
    for (const int id : trackOrder) {
        const auto &track = *tracks.constFind(id);
        if (track.title.contains(query, Qt::CaseInsensitive)
            && (!rating.isValid() || track.ratingId.value_or(0) == rating.toInt())
            && matchesResearchFilter(track.researchTasks, research)) {
            matches.append(id);
        }
    }
    const QSet<int> matchSet(matches.cbegin(), matches.cend());
    const bool sameSelection = matchingTrackIds.size() == matches.size()
        && std::ranges::all_of(matchingTrackIds, [&matchSet](const int id) { return matchSet.contains(id); });
    if (resetPlaybackOrder || !sameSelection || playbackOrder == matchingTrackIds) {
        playbackOrder = matches;
    }
    matchingTrackIds = std::move(matches);
    renderPlaybackOrder();
}

void MusicView::renderPlaybackOrder() {
    const QColor missingColor = Theme::color("trackMissingMetadata");
    const QColor uncertainColor = Theme::color("trackUncertainGenre");
    const QColor researchColor = Theme::color("mediaInProgress");
    const auto *selected = list->currentItem();
    const int selectedId = selected ? selected->data(trackIdRole).toInt() : currentTrackId;
    const int scrollPosition = list->verticalScrollBar()->value();
    visibleTracks.clear();
    list->clear();
    for (const int id : playbackOrder) {
        const auto &track = *tracks.constFind(id);
        auto *item = new QListWidgetItem(track.title, list);
        item->setData(trackIdRole, track.id);
        item->setData(TrackChannelRole, track.channelName);
        item->setData(TrackGenresRole, formatTrackGenres(track.genres));
        item->setData(TrackDurationRole, formatPlaybackTime(qint64(track.durationSeconds) * 1000));
        TrackTaskTags tags;
        if (!track.hasArtist) {
            tags.append({"Künstler fehlt", missingColor});
        }
        if (track.genres.isEmpty()) {
            tags.append({"Genre fehlt", missingColor});
        } else if (track.genreClassificationRatingId == uncertainGenreRatingId) {
            tags.append({"Genre unsicher", uncertainColor});
        } else if (track.genreClassificationRatingId == partiallyCertainGenreRatingId) {
            tags.append({"Genre teilweise sicher", uncertainColor});
        }
        if (!track.ratingId) {
            tags.append({"Bewertung fehlt", missingColor});
        }
        for (const auto &option : trackResearchTaskOptions) {
            if (track.researchTasks.*option.enabled) {
                tags.append({option.label, researchColor});
            }
        }
        if (!tags.isEmpty()) {
            QStringList labels;
            for (const auto &tag : tags) {
                labels.append(tag.label);
            }
            item->setData(TrackTaskTagsRole, QVariant::fromValue(tags));
            item->setData(Qt::AccessibleDescriptionRole, labels.join(" · "));
            item->setToolTip(labels.join('\n'));
        }
        if (const int ratingIndex = ratingFilter->findData(track.ratingId.value_or(0)); track.ratingId && ratingIndex >= 0) {
            item->setData(TrackRatingRole, ratingFilter->itemText(ratingIndex));
            item->setData(TrackRatingIdRole, *track.ratingId);
        }
        item->setData(Qt::DecorationRole, track.thumbnail);
        visibleTracks.insert(track.id, item);
    }
    if (auto *item = visibleTracks.value(selectedId)) {
        list->setCurrentItem(item);
    }

    list->verticalScrollBar()->setValue(scrollPosition);
    updatePlayerControls();
}

void MusicView::refresh() {
    const quint64 revision = ++loadRevision;
    apiClient.getMusicTracks(*this, [this, revision](const std::vector<TrackListItem> &received) {
        if (revision != loadRevision) {
            return;
        }
        tracks.clear();
        sortedTrackIds.clear();
        for (const auto &track : received) {
            tracks.insert(track.id, track);
            sortedTrackIds.append(track.id);
        }
        if (shuffleButton->isChecked()) {
            shuffledTrackIds.removeIf([this](const int id) { return !tracks.contains(id); });
            const QSet<int> shuffledIds(shuffledTrackIds.cbegin(), shuffledTrackIds.cend());
            for (const int id : sortedTrackIds) {
                if (!shuffledIds.contains(id)) {
                    shuffledTrackIds.append(id);
                }
            }
        }
        const auto playing = tracks.constFind(currentTrackId);
        if (playing != tracks.cend() && (audioRequest || player.error() == QMediaPlayer::NoError)) {
            trackTitle->setText(playing->title);
            trackTitle->setToolTip(playing->title);
        }
        renderTracks();
    });
}

void MusicView::openImportDialog() {
    MusicImportDialog dialog(apiClient, window());
    dialog.exec();
}

void MusicView::openCreateGenreDialog() {
    apiClient.getMusicGenreParents(*this, [this](const std::vector<TrackOption> &parents) {
        QDialog dialog(window());
        dialog.setWindowTitle("Genre hinzufügen");
        auto *form = new QFormLayout(&dialog);

        auto *name = new QLineEdit(&dialog);
        form->addRow("&Name", name);
        auto *parentGenre = new QComboBox(&dialog);
        parentGenre->addItem("Ohne Parent");
        for (const auto &parent : parents) {
            parentGenre->addItem(parent.title, parent.id);
        }
        form->addRow("&Parent-Genre", parentGenre);
        auto *hint = new QLabel("Mit „Ohne Parent“ wird ein eigenständiges Genre angelegt.", &dialog);
        hint->setWordWrap(true);
        form->addRow(hint);

        auto *buttons = new QDialogButtonBox(&dialog);
        auto *save = buttons->addButton("Hinzufügen", QDialogButtonBox::AcceptRole);
        buttons->addButton("Abbrechen", QDialogButtonBox::RejectRole);
        prepareFormDialog(dialog, *buttons);
        save->setEnabled(false);

        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(name, &QLineEdit::textChanged, &dialog, [save](const QString &text) {
            save->setEnabled(!text.trimmed().isEmpty());
        });
        connect(buttons, &QDialogButtonBox::accepted, &dialog, [&, this] {
            const auto data = parentGenre->currentData();
            const auto parentId = data.isValid() ? std::optional{data.toInt()} : std::nullopt;
            save->setEnabled(false);
            name->setEnabled(false);
            parentGenre->setEnabled(false);
            apiClient.createMusicGenre(name->text().trimmed(), parentId,
                                       [guard = QPointer(&dialog), save, name, parentGenre](const bool saved) {
                if (!guard) {
                    return;
                }
                if (saved) {
                    guard->accept();
                } else {
                    save->setEnabled(true);
                    name->setEnabled(true);
                    parentGenre->setEnabled(true);
                }
            });
        });
        name->setFocus();
        dialog.exec();
    });
}
