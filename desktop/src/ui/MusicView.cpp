#include "MusicView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "GenreChipStyle.h"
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
#include <QProgressBar>
#include <QPushButton>
#include <QRandomGenerator>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QStringList>
#include <QTimer>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int trackIdRole = Qt::UserRole;
constexpr int trackThumbnailSize = 40;
constexpr int trackLineHeight = 20;
constexpr int trackDetailsWidth = 120;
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

struct TrackChip {
    QString label;
    QColor foreground;
    QColor background;
    QIcon icon;
};

using TrackChips = QList<TrackChip>;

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

QRect trackRowBounds(const QRect &row) {
    const int padding = Theme::metric("spaceSm");
    return row.adjusted(Theme::metric("spaceXl"), padding, -Theme::metric("spaceLg"), -padding);
}

int layoutTrackChips(const TrackChips &chips, const QFontMetrics &metrics, const QRect &area,
                     const int firstRowOffset, QPainter *painter) {
    if (chips.isEmpty() || area.width() <= 0) {
        return 0;
    }
    const int gap = Theme::metric("spaceXs");
    const int inset = Theme::metric("spaceXs") + Theme::metric("spaceTight");
    const QSize iconSize = Theme::iconSize("iconSmall");
    const int height = qMax(trackLineHeight, qMax(metrics.height(), iconSize.height()) + 2 * Theme::metric("spaceTight"));
    int x = firstRowOffset;
    int y = 0;
    for (const auto &[label, foreground, background, icon] : chips) {
        const int iconSpace = icon.isNull() ? 0 : iconSize.width() + gap;
        const int width = qMin(area.width(), metrics.horizontalAdvance(label) + 2 * inset + iconSpace);
        if (x + width > area.width()) {
            x = 0;
            y += height + gap;
        }
        if (painter) {
            const QRect chip(area.topLeft() + QPoint(x, y), QSize(width, height));
            const int radius = Theme::metric("radiusMd");
            painter->setPen(Qt::NoPen);
            painter->setBrush(background);
            painter->drawRoundedRect(chip, radius, radius);
            if (iconSpace > 0 && width >= 2 * inset + iconSize.width()) {
                icon.paint(painter, QRect(chip.left() + inset, chip.top() + (height - iconSize.height()) / 2,
                                          iconSize.width(), iconSize.height()));
            }
            const QRect labelRect = chip.adjusted(inset + iconSpace, 0, -inset, 0);
            painter->setPen(foreground);
            painter->drawText(labelRect, Qt::AlignVCenter | Qt::TextSingleLine,
                              metrics.elidedText(label, Qt::ElideRight, qMax(0, labelRect.width())));
        }
        x += width + gap;
    }
    return y + height;
}

QRect trackTitleRect(const QRect &bounds) {
    const int gap = Theme::metric("spaceMd");
    const int left = bounds.left() + trackThumbnailSize + gap;
    return {left, bounds.top(), qMax(0, bounds.right() + 1 - trackDetailsWidth - gap - left), trackLineHeight};
}

int layoutTrackMetadata(const QModelIndex &index, const QRect &bounds, const QFontMetrics &metrics,
                        QPainter *painter = nullptr) {
    const int metadataOffset = trackLineHeight + Theme::metric("spaceTight");
    const QRect metadata = trackTitleRect(bounds).translated(0, metadataOffset);
    const auto genres = index.data(TrackGenresRole).value<TrackChips>();
    const QString channel = index.data(TrackChannelRole).toString();
    const int channelWidth = qMin(metrics.horizontalAdvance(channel),
                                 genres.isEmpty() ? metadata.width() : metadata.width() / 2);
    if (painter && channelWidth > 0) {
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(QRect(metadata.topLeft(), QSize(channelWidth, trackLineHeight)),
                          Qt::AlignVCenter | Qt::TextSingleLine,
                          metrics.elidedText(channel, Qt::ElideRight, channelWidth));
    }

    const int genreOffset = channelWidth > 0 ? channelWidth + Theme::metric("spaceSm") : 0;
    const int genreHeight = layoutTrackChips(genres, metrics, metadata, genreOffset, painter);
    int height = qMax(trackThumbnailSize, metadataOffset + qMax(trackLineHeight, genreHeight));
    const auto tags = index.data(TrackTaskTagsRole).value<TrackChips>();
    const int gap = Theme::metric("spaceSm");
    const QRect tagArea(metadata.left(), bounds.top() + height + gap, bounds.right() + 1 - metadata.left(), 0);
    const int tagHeight = layoutTrackChips(tags, metrics, tagArea, 0, painter);
    if (tagHeight > 0) {
        height += gap + tagHeight;
    }
    return height;
}

class TrackRowDelegate final : public QStyledItemDelegate {
public:
    explicit TrackRowDelegate(QListWidget *list) : QStyledItemDelegate(list), list(*list) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const auto bounds = trackRowBounds(QRect(0, 0, list.viewport()->width(), 0));
        const int height = layoutTrackMetadata(index, bounds, QFontMetrics(trackDetailFont(option.font)));
        return {0, height + 2 * Theme::metric("spaceSm")};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        paintListItemState(*painter, option.rect, option, false);

        const QRect bounds = trackRowBounds(option.rect);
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
        const QRect durationRect(bounds.right() + 1 - trackDetailsWidth, bounds.top(),
                                 trackDetailsWidth, trackLineHeight);
        const QRect ratingRect = durationRect.translated(0, trackLineHeight + Theme::metric("spaceTight"));
        painter->setFont(detailFont);
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(durationRect, Qt::AlignCenter | Qt::TextSingleLine, duration);
        auto ratingFont = detailFont;
        ratingFont.setPixelSize(Theme::metric("fontBody"));
        painter->setFont(ratingFont);
        painter->setPen(trackRatingColor(index.data(TrackRatingIdRole).toInt()));
        painter->drawText(ratingRect, Qt::AlignCenter | Qt::TextSingleLine, rating);

        const QRect titleRect = trackTitleRect(bounds);
        const auto textFlags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine;
        auto titleFont = option.font;
        titleFont.setPixelSize(Theme::metric("fontTitle"));
        titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(titleFont);
        painter->setPen(option.palette.text().color());
        painter->drawText(titleRect, textFlags,
            QFontMetrics(titleFont).elidedText(index.data().toString(), Qt::ElideRight, titleRect.width()));

        painter->setFont(detailFont);
        painter->setRenderHint(QPainter::Antialiasing);
        layoutTrackMetadata(index, bounds, detailMetrics, painter);

        if (index.row() + 1 < index.model()->rowCount()) {
            auto divider = Theme::color("borderSubtle");
            divider.setAlpha(112);
            const int thickness = Theme::metric("borderWidth");
            painter->fillRect(option.rect.left(), option.rect.bottom() + 1 - thickness,
                              option.rect.width(), thickness, divider);
        }
        painter->restore();
    }

private:
    const QListWidget &list;
};

class MusicImportProgressBar final : public QProgressBar {
public:
    explicit MusicImportProgressBar(QWidget *parent) : QProgressBar(parent) {
        setRange(0, 0);
        setTextVisible(false);
        setAccessibleName("Download läuft");
        setFixedHeight(Theme::metric("spaceSm"));

        animation.setStartValue(0.0);
        animation.setEndValue(1.0);
        animation.setDuration(1400);
        animation.setLoopCount(-1);
        connect(&animation, &QVariantAnimation::valueChanged, this, [this] { update(); });
    }

protected:
    void showEvent(QShowEvent *event) override {
        QProgressBar::showEvent(event);
        animation.start();
    }

    void hideEvent(QHideEvent *event) override {
        animation.stop();
        QProgressBar::hideEvent(event);
    }

    void paintEvent(QPaintEvent *) override {
        const QRectF groove(rect());
        const qreal radius = groove.height() / 2;
        const qreal segmentWidth = groove.width() / 3;
        const qreal x = (groove.width() + segmentWidth) * animation.currentValue().toReal() - segmentWidth;

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath groovePath;
        groovePath.addRoundedRect(groove, radius, radius);
        painter.fillPath(groovePath, Theme::color("surfaceInput"));
        painter.setClipPath(groovePath);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Theme::color("primaryAction"));
        painter.drawRoundedRect(QRectF(x, 0, segmentWidth, groove.height()), radius, radius);
    }

private:
    QVariantAnimation animation;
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
        activityLayout->addWidget(new MusicImportProgressBar(activity), 1);
        elapsedLabel = new QLabel(activity);
        activityLayout->addWidget(elapsedLabel);
        activity->hide();
        form->addRow(activity);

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

    int importedTrackId() const {
        return trackId;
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
        timer.start(1000);

        apiClient.importMusic(url, *this, [this](const int id, const QString &error) {
            timer.stop();
            importing = false;
            activity->hide();
            if (error.isEmpty()) {
                trackId = id;
                accept();
                return;
            }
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
    QTimer timer;
    QElapsedTimer stopwatch;
    int trackId = 0;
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
        item->setData(TrackDurationRole, formatPlaybackTime(qint64(track.durationSeconds) * 1000));

        TrackChips genres;
        QStringList labels;
        for (const auto &genre : track.genres) {
            const int group = GenreChipStyle::groupForParent(genre.parentName);
            QColor accent(GenreChipStyle::groups[group].accent);
            const QColor foreground = group == GenreChipStyle::standaloneGroup ? accent : Theme::color("textPrimary");
            accent.setAlpha(GenreChipStyle::tint(group));
            genres.append({genre.name, foreground, accent, GenreChipStyle::icon(group)});
            labels.append(genre.name);
        }
        item->setData(TrackGenresRole, QVariant::fromValue(genres));

        TrackChips tags;
        const auto addTag = [&](const QString &label, const QColor &color) {
            auto background = color;
            background.setAlpha(38);
            tags.append({label, color, background, {}});
            labels.append(label);
        };
        if (track.genres.empty()) {
            addTag("Genre fehlt", missingColor);
        } else if (track.genreClassificationRatingId == uncertainGenreRatingId) {
            addTag("Genre unsicher", uncertainColor);
        } else if (track.genreClassificationRatingId == partiallyCertainGenreRatingId) {
            addTag("Genre teilweise sicher", uncertainColor);
        }
        if (!track.ratingId) {
            addTag("Bewertung fehlt", missingColor);
        }
        for (const auto &option : trackResearchTaskOptions) {
            if (track.researchTasks.*option.enabled) {
                addTag(option.label, researchColor);
            }
        }
        if (!tags.isEmpty()) {
            item->setData(TrackTaskTagsRole, QVariant::fromValue(tags));
        }
        if (!labels.isEmpty()) {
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
    if (dialog.exec() == QDialog::Accepted) {
        openTrackInformation(dialog.importedTrackId());
    }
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
