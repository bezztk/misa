#include "MusicView.h"

#include "../api/ApiClient.h"
#include "AnimationOverlay.h"
#include "ChipStyle.h"
#include "DialogUtils.h"
#include "EntityContextMenu.h"
#include "EntityTitle.h"
#include "GenreChipStyle.h"
#include "ListUi.h"
#include "MediaImages.h"
#include "Theme.h"
#include "TrackInformationDialog.h"
#include "TrackResearchUi.h"
#include "VolumePopup.h"
#include "resources/Animations.h"
#include "resources/Icons.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaMetaData>
#include <QMessageBox>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QRandomGenerator>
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

class MusicView::LibraryContent final : public QWidget {
public:
    using QWidget::QWidget;

    void setCover(const QPixmap &pixmap) {
        if (cover.cacheKey() == pixmap.cacheKey()) return;
        cover = pixmap;
        blurredCover = {};
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        if (cover.isNull() || size().isEmpty()) return;

        const qreal scale = devicePixelRatioF();
        if (blurredCover.size() != size() * scale || blurredCover.devicePixelRatio() != scale) {
            blurredCover = blurredMediaPixmap(cover, mediaImageCrop(cover, size()), size(), scale, 12);
        }
        QPainter painter(this);
        painter.drawPixmap(rect(), blurredCover);
        painter.fillRect(rect(), Theme::color("mediaScrim"));
    }

private:
    QPixmap cover;
    QPixmap blurredCover;
};

namespace {
constexpr int trackIdRole = Qt::UserRole;
constexpr int trackEntityTypeId = 14;
constexpr int trackThumbnailSize = 40;
constexpr int trackLineHeight = 20;
constexpr int uncertainGenreRatingId = 1;
constexpr int partiallyCertainGenreRatingId = 2;
constexpr int certainGenreRatingId = 3;

enum TrackRole {
    TrackChannelRole = Qt::UserRole + 1,
    TrackGenresRole,
    TrackDurationRole,
    TrackTitleColorRole,
    TrackFavoriteRole,
    TrackTagsRole,
    TrackActiveRole,
};

QString formatPlaybackTime(const qint64 milliseconds) {
    const qint64 seconds = milliseconds / 1000;
    return QString("%1:%2").arg(seconds / 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
}

QFont trackDetailFont(QFont font) {
    font.setPixelSize(Theme::metric("fontCaption"));
    return font;
}

QRect trackRowBounds(const QRect &row) {
    const int padding = Theme::metric("spaceSm");
    return row.adjusted(Theme::metric("spaceXl"), padding, -Theme::metric("spaceMd"), -padding);
}

QRect trackTextRect(const QRect &bounds, const int durationWidth) {
    const int left = bounds.left() + trackThumbnailSize + Theme::metric("spaceMd");
    const int right = bounds.right() + 1 - durationWidth - Theme::metric("spaceSm");
    return {left, bounds.top(), qMax(0, right - left), trackLineHeight};
}

void paintTrackMetadata(QPainter &painter, const QModelIndex &index, const QRect &metadata,
                       const QFontMetrics &metrics) {
    const auto genres = index.data(TrackGenresRole).value<ChipStyle::Chips>();
    const QString channel = index.data(TrackChannelRole).toString();
    const int channelWidth = qMin(metrics.horizontalAdvance(channel),
                                 genres.isEmpty() ? metadata.width() : metadata.width() / 2);
    if (channelWidth > 0) {
        painter.setPen(Theme::color("textSecondary"));
        painter.drawText(QRect(metadata.topLeft(), QSize(channelWidth, trackLineHeight)),
                         Qt::AlignVCenter | Qt::TextSingleLine,
                         metrics.elidedText(channel, Qt::ElideRight, channelWidth));
    }

    const int genreOffset = channelWidth > 0 ? channelWidth + Theme::metric("spaceSm") : 0;
    ChipStyle::paint(painter, genres, metrics, metadata.adjusted(genreOffset, 0, 0, 0));
}

class TrackRowDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        const int height = qMax(trackThumbnailSize, 2 * trackLineHeight + Theme::metric("spaceTight"));
        return {0, height + 2 * Theme::metric("spaceSm")};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        if (selected || option.state.testFlag(QStyle::State_MouseOver)) {
            painter->fillRect(option.rect, QColor(0, 0, 0, selected ? 26 : 17));
        }
        if (index.data(TrackActiveRole).toBool()) {
            auto highlight = Theme::color("textPrimary");
            highlight.setAlpha(24);
            painter->fillRect(option.rect, highlight);
        }
        if (!selected && option.state.testFlag(QStyle::State_HasFocus)) {
            auto focusOption = option;
            focusOption.state.setFlag(QStyle::State_MouseOver, false);
            paintListItemState(*painter, option.rect, focusOption, false);
        }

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
        const int durationWidth = detailMetrics.horizontalAdvance(duration);
        const int lineOffset = trackLineHeight + Theme::metric("spaceTight");
        const QRect durationRect(bounds.right() + 1 - durationWidth, bounds.top(),
                                 durationWidth, bounds.height());
        painter->setFont(detailFont);
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(durationRect, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, duration);

        const QRect titleRow = trackTextRect(bounds, durationWidth);
        const auto tags = index.data(TrackTagsRole).value<ChipStyle::Chips>();
        const int titleGap = Theme::metric("spaceSm");
        const int reservedForTags = tags.isEmpty() ? 0
            : qMin(titleRow.width() / 2, ChipStyle::preferredWidth(tags, detailMetrics) + titleGap);
        auto titleFont = option.font;
        titleFont.setPixelSize(Theme::metric("fontTitle"));
        titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        const QFontMetrics titleMetrics(titleFont);
        const QRect titleText = EntityTitle::paintFavorite(*painter, titleRow, index.data(TrackFavoriteRole).toBool());
        const int titleLimit = qMax(0, titleText.width() - reservedForTags);
        const QString title = titleMetrics.elidedText(index.data().toString(), Qt::ElideRight, titleLimit);
        painter->setFont(titleFont);
        const auto color = index.data(TrackTitleColorRole).value<QColor>();
        painter->setPen(color.isValid() ? color : Theme::color("textSecondary"));
        painter->drawText(titleText, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, title);

        painter->setFont(detailFont);
        const int tagsOffset = title.isEmpty() ? 0 : titleMetrics.horizontalAdvance(title) + titleGap;
        ChipStyle::paint(*painter, tags, detailMetrics, titleText.adjusted(tagsOffset, 0, 0, 0));
        paintTrackMetadata(*painter, index, titleRow.translated(0, lineOffset), detailMetrics);
        painter->restore();
    }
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

        firefoxCookies = new QCheckBox("&Firefox-Sitzungscookies verwenden", this);
        form->addRow(firefoxCookies);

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

        const bool useFirefoxCookies = firefoxCookies->isChecked();
        firefoxCookies->setChecked(false);
        importing = true;
        updateControls();
        errorLabel->hide();
        stopwatch.start();
        updateElapsed();
        activity->show();
        timer.start(1000);

        apiClient.importMusic(url, useFirefoxCookies, *this, [this](const int id, const QString &error) {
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
        firefoxCookies->setEnabled(!importing);
        cancelButton->setEnabled(!importing);
        importButton->setEnabled(!importing && !urlField->text().trimmed().isEmpty());
    }

    ApiClient &apiClient;
    QLineEdit *urlField;
    QCheckBox *firefoxCookies;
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
    : ViewTemplate("Titel suchen", {
          {"Titel importieren …", [this] { openImportDialog(); }, Icons::get(Icons::Add)},
          {"Genre hinzufügen …", [this] { openCreateGenreDialog(); }, Icons::get(Icons::Add)},
      }, parent),
      apiClient(apiClient) {
    setStatusPosition(StatusPosition::TopRight);

    auto *filters = new QWidget(this);
    auto *controls = new QVBoxLayout(filters);
    controls->setContentsMargins(0, 0, 0, 0);
    const int spacing = Theme::metric("spaceXs");
    controls->setSpacing(spacing);
    auto *ratingLabel = new QLabel("Bewertung", filters);
    controls->addWidget(ratingLabel);
    ratingFilter = addFilterComboBox(*controls, "Bewertung");
    ratingLabel->setBuddy(ratingFilter);
    ratingFilter->addItem("Alle Bewertungen");
    ratingFilter->addItem("Keine Bewertung", 0);
    ratingFilter->setMinimumWidth(ratingFilter->sizeHint().width() + Theme::metric("spaceSm"));
    controls->addSpacing(spacing);
    auto *genreLabel = new QLabel("Genre", filters);
    controls->addWidget(genreLabel);
    genreFilter = addFilterComboBox(*controls, "Genre");
    genreLabel->setBuddy(genreFilter);
    genreFilter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    genreFilter->setMinimumContentsLength(12);
    genreFilter->addItem("Alle Genres");
    classificationFilter = new QPushButton("Nur ohne Klassifikation", filters);
    classificationFilter->setCheckable(true);
    classificationFilter->setFixedHeight(Theme::metric("formFieldHeight"));
    classificationFilter->setCursor(Qt::PointingHandCursor);
    classificationFilter->setStyleSheet(Theme::style(R"(
        QPushButton {
            background: ${surfaceInput};
            color: ${textPrimary};
            border: ${borderWidth}px solid ${borderControl};
            border-radius: 0;
            font-size: ${fontBody}px;
            font-weight: ${fontWeightMedium};
            padding: 0 ${spaceMd}px;
        }
        QPushButton:hover { background: ${stateHover}; }
        QPushButton:pressed { background: ${statePressed}; }
        QPushButton:checked { background: ${stateSelected}; }
        QPushButton:focus { border-color: ${borderFocus}; }
    )"));
    controls->addSpacing(spacing);
    controls->addWidget(classificationFilter);
    addTagFilters(apiClient, filters);

    libraryContent = new LibraryContent(this);
    auto *layout = new QVBoxLayout(libraryContent);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    list = new QListWidget(libraryContent);
    list->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setAccessibleName("Musiktitel");
    list->setMouseTracking(true);
    list->viewport()->setAutoFillBackground(false);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setResizeMode(QListView::Adjust);
    list->setItemDelegate(new TrackRowDelegate(list));
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(list, 1);
    auto *playerBar = createPlayerBar();
    layout->addWidget(playerBar);
    addContentWidget(libraryContent, list);

    auto *playerAnimation = new AnimationOverlay(*libraryContent, *playerBar, {
        .files = Animations::cheerleader,
        .maximumSize = QSize(180, 160),
        .placement = [](const QRect &bar, const QRect &) {
            return QRect(0, 0, bar.left() + qRound(bar.width() * 0.8), bar.top());
        },
        .alignment = Qt::AlignRight | Qt::AlignBottom,
        .playCount = -1,
    });
    playerAnimation->play();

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
    connect(&player, &QMediaPlayer::metaDataChanged, this, &MusicView::updateActiveTrackAppearance);
    connect(&player, &QMediaPlayer::errorOccurred, this, [this] {
        finishPlaybackSession(false);
        updateTimeline();
        if (audioBuffer.isOpen()) {
            EntityTitle::setLabel(*trackTitle, "Titel konnte nicht abgespielt werden.");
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
    connect(this, &ViewTemplate::searchTextChanged, this, [this] { renderTracks(); });
    connect(this, &ViewTemplate::tagFiltersChanged, this, [this] { renderTracks(); });
    connect(ratingFilter, &QComboBox::currentIndexChanged, this, [this] { renderTracks(); });
    connect(genreFilter, &QComboBox::currentIndexChanged, this, [this] { renderTracks(); });
    connect(classificationFilter, &QPushButton::toggled, this, [this] { renderTracks(); });

    connect(&apiClient, &ApiClient::musicChanged, this, &MusicView::refresh);
    connect(&apiClient, &ApiClient::tagCatalogChanged, this, &MusicView::refresh);
    connect(&apiClient, &ApiClient::entityTagsChanged, this, [this](const int entityId) {
        if (tracks.contains(entityId)) {
            refresh();
        }
    });
    connect(this, &ViewTemplate::tagCatalogUpdated, this, [this](const TagCatalog &catalog) {
        const QVariant selected = ratingFilter->currentData();
        {
            const QSignalBlocker blocker(ratingFilter);
            ratingFilter->clear();
            ratingFilter->addItem("Alle Bewertungen");
            ratingFilter->addItem("Keine Bewertung", 0);
            const auto &ratings = catalog.ratingClassifications;
            const auto trackRating = std::ranges::find(ratings, trackEntityTypeId, &TagClassification::entityTypeId);
            if (trackRating != ratings.end() && trackRating->tagGroupId) {
                std::vector<const TagListItem *> choices;
                for (const auto &tag : catalog.tags) {
                    if (!tag.parentId && tag.tagGroupId == trackRating->tagGroupId) {
                        choices.push_back(&tag);
                    }
                }
                std::ranges::stable_sort(choices, {}, [](const auto *tag) { return tag->sortOrder; });
                for (const auto *tag : choices) {
                    ratingFilter->addItem(tag->name, tag->id);
                }
            }
            ratingFilter->setCurrentIndex(qMax(0, ratingFilter->findData(selected)));
        }
        if (selected != ratingFilter->currentData()) {
            renderTracks();
        }
    });
    updatePlayerControls();
    updateTimeline();
}

QWidget *MusicView::createPlayerBar() {
    auto *bar = new QFrame(libraryContent);
    bar->setObjectName("musicPlayerBar");
    auto background = Theme::color("surfacePanel");
    background.setAlpha(160);
    bar->setStyleSheet(Theme::style(R"(
        QFrame#musicPlayerBar {
            background: %1;
            border-top: ${borderWidth}px solid ${surfaceSeparator};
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
    )").arg(background.name(QColor::HexArgb)));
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

    attachVolumePopup(*volumeButton, audioOutput);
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
    EntityTitle::setLabel(*trackTitle, item.text(), tracks.constFind(currentTrackId)->tags);
    trackTitle->setToolTip(item.text());
    audioRequest = apiClient.getTrackAudio(currentTrackId, *this, [this, revision](QByteArray bytes) {
        if (revision != audioRevision) {
            return;
        }
        audioRequest.clear();
        if (bytes.isEmpty()) {
            finishPlaybackSession(false);
            EntityTitle::setLabel(*trackTitle, "Titel konnte nicht geladen werden.");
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
    EntityTitle::setLabel(*trackTitle, {});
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
    updateActiveTrackAppearance();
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
    updateActiveTrackAppearance();
}

void MusicView::showTrackMenu(const QPoint &position) {
    const auto *item = list->itemAt(position);
    if (!item) {
        return;
    }
    const int id = item->data(trackIdRole).toInt();
    const auto index = playbackOrder.indexOf(id);
    const bool canEditOrder = index >= 0 && id != activeTrackId();
    EntityContextMenu::popup(*this, apiClient, trackEntityTypeId, id, list->viewport()->mapToGlobal(position), {
        .edit = [this, id] { openTrackInformation(id); },
        .remove = [this, id, title = item->text()] { confirmTrackDeletion(id, title); },
        .extra = {
            {{}, "Als Nächstes abspielen", [this, id] { changePlaybackOrder(id, QueueAction::PlayNext); }, canEditOrder},
            {{}, "Nach oben", [this, id] { changePlaybackOrder(id, QueueAction::MoveUp); }, canEditOrder && index > 0},
            {{}, "Nach unten", [this, id] { changePlaybackOrder(id, QueueAction::MoveDown); },
             canEditOrder && index + 1 < playbackOrder.size()},
            {{}, "Aus Warteschlange entfernen", [this, id] { changePlaybackOrder(id, QueueAction::Remove); }, canEditOrder}
        }
    });
}

void MusicView::changePlaybackOrder(const int id, const QueueAction action) {
    const int activeId = activeTrackId();
    const auto index = playbackOrder.indexOf(id);
    if (index < 0 || id == activeId) {
        return;
    }
    switch (action) {
        case QueueAction::PlayNext:
            playbackOrder.removeAt(index);
            playbackOrder.insert(playbackOrder.indexOf(activeId) + 1, id);
            break;
        case QueueAction::MoveUp:
            if (index == 0) return;
            playbackOrder.move(index, index - 1);
            break;
        case QueueAction::MoveDown:
            if (index + 1 >= playbackOrder.size()) return;
            playbackOrder.move(index, index + 1);
            break;
        case QueueAction::Remove:
            playbackOrder.removeAt(index);
            break;
    }
    renderPlaybackOrder();
    if (auto *moved = visibleTracks.value(id)) {
        list->scrollToItem(moved);
    }
}

void MusicView::confirmTrackDeletion(const int id, const QString &title) {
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

void MusicView::updateActiveTrackAppearance() {
    if (auto *item = visibleTracks.value(currentTrackId)) {
        item->setData(TrackActiveRole, hasPlaybackSession);
    }
    const QImage cover = hasPlaybackSession && player.sourceDevice() == &audioBuffer
        ? player.metaData().value(QMediaMetaData::CoverArtImage).value<QImage>() : QImage{};
    libraryContent->setCover(QPixmap::fromImage(cover));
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
    const QString query = searchText().trimmed();
    const QVariant rating = ratingFilter->currentData();
    const QVariant genre = genreFilter->currentData();
    const bool hideCertainClassifications = classificationFilter->isChecked();
    QList<int> matches;
    const auto &trackOrder = shuffleButton->isChecked() ? shuffledTrackIds : sortedTrackIds;
    for (const int id : trackOrder) {
        const auto &track = *tracks.constFind(id);
        const auto *trackRating = EntityTitle::rating(track.tags);
        if (track.title.contains(query, Qt::CaseInsensitive)
            && (!rating.isValid() || (trackRating ? trackRating->id : 0) == rating.toInt())
            && (!hideCertainClassifications || track.genreClassificationRatingId != certainGenreRatingId)
            && (!genre.isValid() || std::ranges::find(track.genres, genre.toInt(), &TrackListGenre::id)
                                       != track.genres.end())
            && matchesTagFilters(track.tags)) {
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
    const QColor variantForeground = Theme::color("textOnAction");
    const QColor variantBackground = Theme::color("accent");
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
        const auto *rating = EntityTitle::rating(track.tags);
        item->setData(TrackTitleColorRole, rating ? rating->appearance.color : QColor());
        item->setData(TrackFavoriteRole, EntityTitle::isFavorite(track.tags));
        item->setData(TrackActiveRole, hasPlaybackSession && id == currentTrackId);

        ChipStyle::Chips tags;
        QStringList labels;
        for (const auto &tag : track.tags) {
            auto chip = ChipStyle::tag(tag);
            labels.append(chip.label);
            if (!tag.isRating && tag.systemKey != QStringLiteral("favorite")) {
                tags.append(std::move(chip));
            }
        }
        if (!track.variantName.isEmpty()) {
            tags.append({track.variantName, variantForeground, variantBackground, {}});
            labels.append(track.variantName);
        }

        ChipStyle::Chips genres;
        for (const auto &genre : track.genres) {
            const int group = GenreChipStyle::groupForParent(genre.parentName);
            QColor accent(GenreChipStyle::groups[group].accent);
            const QColor foreground = group == GenreChipStyle::standaloneGroup ? accent : Theme::color("textPrimary");
            accent.setAlpha(GenreChipStyle::tint(group));
            genres.append({genre.name, foreground, accent, GenreChipStyle::icon(group)});
            labels.append(genre.name);
        }
        item->setData(TrackGenresRole, QVariant::fromValue(genres));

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
        if (!rating) {
            addTag("Bewertung fehlt", missingColor);
        }
        for (const auto &option : trackResearchTaskOptions) {
            if (track.researchTasks.*option.enabled) {
                addTag(option.label, researchColor);
            }
        }
        if (!tags.isEmpty()) {
            item->setData(TrackTagsRole, QVariant::fromValue(tags));
        }
        if (!labels.isEmpty()) {
            item->setData(Qt::AccessibleDescriptionRole, labels.join(" · "));
            auto tooltip = (track.title + u'\n' + labels.join(u'\n')).toHtmlEscaped();
            tooltip.replace(u'\n', QStringLiteral("<br>"));
            item->setToolTip(QStringLiteral("<qt>%1</qt>").arg(tooltip));
        }
        item->setData(Qt::DecorationRole, track.thumbnail);
        visibleTracks.insert(track.id, item);
    }
    const int count = list->count();
    setStatusCount(count, "Track", "Tracks");
    if (auto *item = visibleTracks.value(selectedId)) {
        list->setCurrentItem(item);
    }

    list->verticalScrollBar()->setValue(scrollPosition);
    updatePlayerControls();
}

void MusicView::refresh() {
    const quint64 revision = ++loadRevision;
    apiClient.getAssignableMusicGenres(*this, [this, revision](const std::vector<TrackOption> &genres) {
        if (revision != loadRevision) {
            return;
        }
        const QVariant selectedGenre = genreFilter->currentData();
        {
            const QSignalBlocker blocker(genreFilter);
            genreFilter->clear();
            genreFilter->addItem("Alle Genres");
            for (const auto &genre : genres) {
                genreFilter->addItem(genre.title, genre.id);
            }
            genreFilter->setCurrentIndex(qMax(0, genreFilter->findData(selectedGenre)));
        }
        if (selectedGenre != genreFilter->currentData()) {
            renderTracks();
        }
    });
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
            EntityTitle::setLabel(*trackTitle, playing->title, playing->tags);
            trackTitle->setToolTip(playing->title);
        }
        {
            const QSignalBlocker blocker(this);
            setTagFilterEntries(received, &TrackListItem::tags);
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
