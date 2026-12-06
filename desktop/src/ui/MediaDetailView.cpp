#include "MediaDetailView.h"
#include "Theme.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "FlowLayout.h"
#include "MediaImages.h"
#include "MediaSeriesView.h"
#include "MediaUi.h"
#include "resources/Icons.h"

#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLinearGradient>
#include <QLocale>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QUrl>

#include <utility>

namespace {
constexpr int KEYWORD_PREVIEW = 12;

QLabel *sectionTitle(const QString &text, QWidget *parent) {
    auto *label = mediaText(text, parent);
    label->setObjectName("mediaSectionTitle");
    return label;
}

QString productionLabel(const QString &status) {
    const std::pair<const char *, const char *> labels[]{
        {"Released", "Veröffentlicht"}, {"Returning Series", "Laufend"}, {"Ended", "Beendet"},
        {"Canceled", "Eingestellt"}, {"In Production", "In Produktion"}, {"Planned", "Geplant"},
        {"Post Production", "In Nachbearbeitung"}, {"Rumored", "Gerücht"}, {"Pilot", "Pilotfolge"}
    };
    for (const auto &[key, label] : labels) {
        if (status == QString::fromLatin1(key)) {
            return QString::fromUtf8(label);
        }
    }
    return status;
}

QString tmdbRatingText(const Media &media) {
    const QLocale locale(QLocale::German);
    QStringList summary;
    if (media.tmdbVoteAverage && media.tmdbVoteCount != 0) {
        summary.append(QString("%1/10").arg(locale.toString(*media.tmdbVoteAverage, 'f', 1)));
    }
    if (media.tmdbVoteCount) {
        summary.append(*media.tmdbVoteCount == 1 ? QStringLiteral("1 Stimme")
            : QString("%1 Stimmen").arg(locale.toString(*media.tmdbVoteCount)));
    }
    return summary.isEmpty() ? QString() : QString("TMDB · %1").arg(summary.join(" · "));
}

bool isTrailerUrl(const QUrl &url) {
    return url.scheme() == "https" && url.host() == "www.youtube.com" && url.path() == "/watch";
}

void setTags(QLayout &layout, const QStringList &tags, const char *styleName, const qsizetype count) {
    while (auto *item = layout.takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (qsizetype index = 0; index < count; ++index) {
        auto *tag = new QLabel(tags[index], layout.parentWidget());
        tag->setObjectName(styleName);
        tag->setTextFormat(Qt::PlainText);
        tag->setWordWrap(true);
        layout.addWidget(tag);
    }
    layout.parentWidget()->setVisible(count > 0);
}
}

class MediaDetailHero final : public QWidget {
public:
    explicit MediaDetailHero(QWidget *parent) : QWidget(parent) {
        QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        policy.setHeightForWidth(true);
        setSizePolicy(policy);
    }

    void setBackdrop(const QPixmap &image) {
        backdrop = image;
        update();
    }

    int heightForWidth(const int width) const override {
        return qMax(minimumHeight(), QWidget::heightForWidth(width));
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        const QRect bounds = rect();
        const QColor surface = Theme::color("surfaceBase");
        if (backdrop.isNull()) {
            QLinearGradient background(0, 0, 0, height());
            background.setColorAt(0, Theme::color("surfaceRaised"));
            background.setColorAt(1, surface);
            painter.fillRect(bounds, background);
            return;
        }
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QRect source(QPoint(), size().scaled(backdrop.size(), Qt::KeepAspectRatio));
        source.moveCenter(backdrop.rect().center());
        painter.drawPixmap(bounds, backdrop, source);

        const QColor scrim = Theme::color("mediaScrim");
        QColor clear = scrim;
        clear.setAlpha(0);
        QColor strong = scrim;
        strong.setAlpha(220);
        QColor soft = scrim;
        soft.setAlpha(90);

        QLinearGradient side(0, 0, width(), 0);
        side.setColorAt(0, scrim);
        side.setColorAt(0.35, scrim);
        side.setColorAt(0.68, soft);
        side.setColorAt(1, clear);
        painter.fillRect(bounds, side);

        QLinearGradient vertical(0, 0, 0, height());
        vertical.setColorAt(0, scrim);
        vertical.setColorAt(0.22, clear);
        vertical.setColorAt(0.64, strong);
        vertical.setColorAt(0.91, surface);
        vertical.setColorAt(1, surface);
        painter.fillRect(bounds, vertical);
    }

private:
    QPixmap backdrop;
};

MediaDetailView::MediaDetailView(ApiClient &apiClient, QWidget *parent) : QScrollArea(parent) {
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setStyleSheet(Theme::style(Theme::mediaDetail));

    auto *content = new QWidget();
    content->setObjectName("mediaDetailContent");
    content->setAttribute(Qt::WA_StyledBackground);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    hero = new MediaDetailHero(content);
    auto *heroLayout = new QVBoxLayout(hero);
    heroLayout->setContentsMargins(32, 16, 32, 24);
    heroLayout->setSpacing(Theme::metric("spaceMd"));
    auto *heroControls = new QHBoxLayout();
    auto *back = new QToolButton(hero);
    back->setObjectName("mediaDetailBack");
    back->setIcon(Icons::get(Icons::ChevronLeft));
    back->setAccessibleName("Zurück zur Liste");
    back->setToolTip("Zurück zur Liste");
    back->setCursor(Qt::PointingHandCursor);
    heroControls->addWidget(back);
    heroControls->addStretch(1);
    trailer = new QPushButton(Icons::get(Icons::Play), "Trailer ansehen", hero);
    trailer->setObjectName("mediaTrailer");
    trailer->setCursor(Qt::PointingHandCursor);
    heroControls->addWidget(trailer);
    heroLayout->addLayout(heroControls);
    heroLayout->addStretch(1);
    connect(back, &QToolButton::clicked, this, &MediaDetailView::backRequested);

    heading = new QHBoxLayout();
    heading->setSpacing(32);
    cover = new MediaImage(hero, Qt::KeepAspectRatio);
    cover->setAccessibleName("Poster vergrößern");
    cover->setCursor(Qt::PointingHandCursor);
    auto *posterShadow = new QGraphicsDropShadowEffect(cover);
    posterShadow->setBlurRadius(34);
    posterShadow->setOffset(0, 7);
    posterShadow->setColor(Theme::color("mediaScrim"));
    cover->setGraphicsEffect(posterShadow);
    heading->addWidget(cover, 0, Qt::AlignLeft | Qt::AlignBottom);
    connect(cover, &MediaImage::clicked, this, [this] {
        showMediaImage(this, mediaImageFile(mediaImagePath(media, "poster", media.posterPath)));
    });

    auto *introColumn = new QWidget(hero);
    auto *introPlacement = new QHBoxLayout(introColumn);
    introPlacement->setContentsMargins(0, 0, 0, 0);
    auto *introPanel = new QWidget(introColumn);
    introPanel->setMaximumWidth(720);
    introPlacement->addWidget(introPanel, 1);
    introPlacement->addStretch();
    auto *intro = new QVBoxLayout(introPanel);
    intro->setContentsMargins(0, 0, 0, 0);
    intro->setSpacing(Theme::metric("spaceSm"));
    title = mediaText({}, introPanel);
    title->setObjectName("mediaDetailTitle");
    intro->addWidget(title);
    originalTitle = mediaText({}, introPanel);
    originalTitle->setObjectName("mediaMutedText");
    intro->addWidget(originalTitle);
    facts = mediaText({}, introPanel);
    facts->setObjectName("mediaMutedText");
    intro->addWidget(facts);
    auto *genreTags = new QWidget(introPanel);
    genres = new FlowLayout(genreTags);
    genres->setSpacing(Theme::metric("spaceXs"));
    intro->addWidget(genreTags);
    description = new MediaDescription(420, introPanel);
    description->setObjectName("mediaHeroDescription");
    intro->addWidget(description);
    tmdbRating = mediaText({}, introPanel);
    tmdbRating->setObjectName("mediaTmdbRating");
    intro->addWidget(tmdbRating);

    heading->addWidget(introColumn, 1, Qt::AlignBottom);
    heroLayout->addLayout(heading);
    layout->addWidget(hero);

    auto *actionBar = new QWidget(content);
    actionBar->setObjectName("mediaActionBar");
    actionBar->setAttribute(Qt::WA_StyledBackground);
    actions = new QHBoxLayout(actionBar);
    actions->setContentsMargins(32, 8, 32, 16);
    actions->setSpacing(Theme::metric("spaceXl"));
    actionControls = new QHBoxLayout();
    actionControls->setSpacing(Theme::metric("spaceMd"));
    auto *statusField = new QVBoxLayout();
    statusField->setSpacing(Theme::metric("spaceXs"));
    auto *statusLabel = new QLabel("&Status", actionBar);
    statusLabel->setObjectName("mediaFieldLabel");
    watchStatus = new QComboBox(actionBar);
    addMediaWatchStatuses(*watchStatus);
    statusLabel->setBuddy(watchStatus);
    statusField->addWidget(statusLabel);
    statusField->addWidget(watchStatus);
    actionControls->addLayout(statusField);
    auto *ratingField = new QVBoxLayout();
    ratingField->setSpacing(Theme::metric("spaceXs"));
    auto *ratingLabel = new QLabel("&Bewertung", actionBar);
    ratingLabel->setObjectName("mediaFieldLabel");
    rating = new QComboBox(actionBar);
    ratingLabel->setBuddy(rating);
    ratingField->addWidget(ratingLabel);
    ratingField->addWidget(rating);
    actionControls->addLayout(ratingField);
    noteButton = new QToolButton(actionBar);
    noteButton->setObjectName("mediaNoteButton");
    noteButton->setIconSize(QSize(16, 16));
    noteButton->setFixedSize(38, 38);
    noteButton->setCursor(Qt::PointingHandCursor);
    actionControls->addWidget(noteButton, 0, Qt::AlignBottom | Qt::AlignLeft);
    actionControls->addStretch();
    actions->addLayout(actionControls);
    layout->addWidget(actionBar);

    columns = new QHBoxLayout();
    columns->setContentsMargins(32, 16, 32, 24);
    columns->setSpacing(Theme::metric("spaceXl"));
    primaryColumn = new QWidget(content);
    auto *main = new QVBoxLayout(primaryColumn);
    main->setContentsMargins(0, 0, 0, 0);
    main->setSpacing(Theme::metric("spaceLg"));
    series = new MediaSeriesView(apiClient, primaryColumn);
    main->addWidget(series);
    actions->addWidget(series->progressWidget(), 1);
    actions->addStretch(1);

    gallerySection = new QWidget(primaryColumn);
    auto *galleryLayout = new QVBoxLayout(gallerySection);
    galleryLayout->setContentsMargins(0, 0, 0, 0);
    galleryLayout->addWidget(sectionTitle("Weitere Bilder", gallerySection));
    gallery = new MediaGallery(gallerySection);
    galleryLayout->addWidget(gallery);
    main->addWidget(gallerySection);
    main->addStretch(1);
    columns->addWidget(primaryColumn, 3);

    columnDivider = new QWidget(content);
    columnDivider->setObjectName("mediaColumnDivider");
    columnDivider->setAttribute(Qt::WA_StyledBackground);
    columnDivider->setFixedWidth(1);
    columnDivider->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    columns->addWidget(columnDivider);

    detailsColumn = new QWidget(content);
    auto *details = new QVBoxLayout(detailsColumn);
    details->setContentsMargins(0, 0, 0, 0);
    details->setSpacing(Theme::metric("spaceLg"));
    metadataSection = new QWidget(detailsColumn);
    auto *metadataLayout = new QVBoxLayout(metadataSection);
    metadataLayout->setContentsMargins(0, 0, 0, 0);
    metadataLayout->addWidget(sectionTitle("Details", metadataSection));
    metadata = new QFormLayout();
    metadata->setRowWrapPolicy(QFormLayout::WrapLongRows);
    metadata->setLabelAlignment(Qt::AlignLeft);
    metadata->setHorizontalSpacing(Theme::metric("spaceMd"));
    metadata->setVerticalSpacing(Theme::metric("spaceSm"));
    metadata->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    metadataLayout->addLayout(metadata);
    details->addWidget(metadataSection);

    keywordSection = new QWidget(detailsColumn);
    auto *keywordLayout = new QVBoxLayout(keywordSection);
    keywordLayout->setContentsMargins(0, 0, 0, 0);
    keywordLayout->addWidget(sectionTitle("Keywords", keywordSection));
    auto *keywordTags = new QWidget(keywordSection);
    keywords = new FlowLayout(keywordTags);
    keywords->setSpacing(Theme::metric("spaceXs"));
    keywordLayout->addWidget(keywordTags);
    moreKeywords = new QToolButton(keywordSection);
    moreKeywords->setAutoRaise(true);
    moreKeywords->setCheckable(true);
    moreKeywords->setCursor(Qt::PointingHandCursor);
    keywordLayout->addWidget(moreKeywords, 0, Qt::AlignLeft);
    details->addWidget(keywordSection);

    noteSection = new QWidget(detailsColumn);
    auto *noteLayout = new QVBoxLayout(noteSection);
    noteLayout->setContentsMargins(0, 0, 0, 0);
    noteLayout->setSpacing(Theme::metric("spaceSm"));
    noteLayout->addWidget(sectionTitle("Persönliche Notiz", noteSection));
    noteText = mediaText({}, noteSection);
    noteText->setTextInteractionFlags(Qt::TextSelectableByMouse);
    noteLayout->addWidget(noteText);
    noteSection->hide();
    details->addWidget(noteSection);
    details->addStretch(1);
    columns->addWidget(detailsColumn, 1);
    connect(moreKeywords, &QToolButton::toggled, this, &MediaDetailView::updateKeywords);
    connect(trailer, &QPushButton::clicked, this, [this] {
        const QUrl url(media.trailerUrl);
        if (isTrailerUrl(url)) {
            QDesktopServices::openUrl(url);
        }
    });

    const auto updateRatingOptions = [this, &apiClient] {
        rating->clear();
        rating->addItem("Nicht bewertet");
        const auto &options = apiClient.metadata().mediaRatings;
        for (const MetadataItem &option : options) {
            rating->addItem(option.displayName.value(), option.id);
        }
        setRating(savedRating);
        rating->setEnabled(!options.empty() && ratingUpdateEntityId == 0);
    };
    connect(&apiClient, &ApiClient::metadataReceived, this, updateRatingOptions);
    updateRatingOptions();
    connect(rating, &QComboBox::activated, this, [this, &apiClient](const int index) {
        const QVariant data = rating->itemData(index);
        const auto value = data.isValid()
            ? std::optional(static_cast<MediaRating>(data.toInt()))
            : std::nullopt;
        if (value != savedRating) {
            ratingUpdateEntityId = media.entityId;
            rating->setEnabled(false);
            apiClient.updateMediaRating(media.entityId, value);
        }
    });
    connect(&apiClient, &ApiClient::mediaRatingUpdateFinished, this,
            [this](const int id, const std::optional<MediaRating> value, const bool successful) {
                if (id == ratingUpdateEntityId) {
                    ratingUpdateEntityId = 0;
                    if (id == media.entityId) {
                        setRating(successful ? value : savedRating);
                    }
                    rating->setEnabled(true);
                }
            });
    connect(watchStatus, &QComboBox::activated, this, [this, &apiClient](const int index) {
        const int status = watchStatus->itemData(index).toInt();
        if (status != media.watchStatusId) {
            statusEntityId = media.entityId;
            pendingWatchStatus = status;
            statusRequestId = apiClient.updateMediaPersonalData(media.entityId, {{"watch_status_id", status}});
            watchStatus->setEnabled(false);
        }
    });
    connect(noteButton, &QToolButton::clicked, this, [this, &apiClient] {
        openNoteDialog(apiClient);
    });
    connect(&apiClient, &ApiClient::mediaPersonalDataUpdateFinished, this,
            [this](const int id, const bool successful) {
                if (id == statusRequestId) {
                    statusRequestId = 0;
                    if (media.entityId == statusEntityId) {
                        if (successful) {
                            media.watchStatusId = pendingWatchStatus;
                        }
                        watchStatus->setCurrentIndex(watchStatus->findData(media.watchStatusId));
                    }
                    watchStatus->setEnabled(true);
                } else if (id == personalRequestId) {
                    personalRequestId = 0;
                    if (successful && media.entityId == personalEntityId) {
                        media.personalNotes = pendingNotes;
                    }
                    noteButton->setEnabled(true);
                    updateNote();
                }
            });

    layout->addLayout(columns);
    layout->addStretch(1);
    setWidget(content);
    updateLayout();
}

void MediaDetailView::setMedia(const Media &entry) {
    media = entry;
    setRating(media.personalRating);
    const bool isSeries = media.mediaType == "tv";
    title->setText(media.displayTitle());
    originalTitle->setText(media.originalTitle);
    originalTitle->setVisible(!media.originalTitle.isEmpty() && media.originalTitle != title->text());

    QStringList info;
    if (media.releaseDate.isValid()) {
        info.append(QString::number(media.releaseDate.year()));
    }
    if (isSeries && media.seasonCount > 0) {
        info.append(media.seasonCount == 1 ? QStringLiteral("1 Staffel")
                                                : QString("%1 Staffeln").arg(media.seasonCount));
    } else if (!isSeries && media.runtimeMinutes) {
        info.append(QString("%1 Min.").arg(*media.runtimeMinutes));
    }
    if (!media.productionStatus.isEmpty()) {
        info.append(productionLabel(media.productionStatus));
    }
    facts->setText(info.join(" · "));
    facts->setVisible(!info.isEmpty());
    setTags(*genres, media.genres, "mediaGenre", media.genres.size());
    description->setText(media.description);
    description->setVisible(!media.description.isEmpty());
    tmdbRating->setText(tmdbRatingText(media));
    tmdbRating->setVisible(!tmdbRating->text().isEmpty());
    trailer->setVisible(isTrailerUrl(QUrl(media.trailerUrl)));

    const QString posterFile = mediaImageFile(mediaImagePath(media, "poster", media.posterPath));
    cover->setVisible(QFileInfo(posterFile).isFile());
    cover->setFile(posterFile, QSize(520, 780));
    const QString backdropFile = mediaImageFile(mediaImagePath(media, "backdrop", media.backdropPath));
    const int imageRequest = ++backdropRequestId;
    hero->setBackdrop({});
    const QSize backdropSize(1920, 1440);
    loadMediaPixmap(*this, backdropFile, backdropSize, [this, imageRequest](const QPixmap &image) {
        if (imageRequest == backdropRequestId) {
            hero->setBackdrop(image);
        }
    });

    const bool statusPending = statusRequestId != 0 && media.entityId == statusEntityId;
    watchStatus->setEnabled(statusRequestId == 0);
    watchStatus->setCurrentIndex(watchStatus->findData(statusPending ? pendingWatchStatus : media.watchStatusId));
    noteButton->setEnabled(personalRequestId == 0);

    QStringList galleryFiles;
    for (int index = 0; index < qMin<qsizetype>(media.additionalBackdropPaths.size(), 4); ++index) {
        if (media.additionalBackdropPaths[index] == media.backdropPath) {
            continue;
        }
        const QString file = mediaImageFile(mediaImagePath(media, QString("backdrops/%1").arg(index + 1),
                                                          media.additionalBackdropPaths[index]));
        if (QFileInfo(file).isFile()) {
            galleryFiles.append(file);
        }
    }
    gallery->setFiles(galleryFiles);
    gallerySection->setVisible(!galleryFiles.isEmpty());
    primaryColumn->setVisible(isSeries || !galleryFiles.isEmpty());
    updateMetadata();
    keywordSection->setVisible(!media.keywords.isEmpty());
    moreKeywords->setChecked(false);
    updateKeywords();
    updateNote();
    series->setMedia(media);
    verticalScrollBar()->setValue(0);
}

void MediaDetailView::resizeEvent(QResizeEvent *event) {
    QScrollArea::resizeEvent(event);
    updateLayout();
}

void MediaDetailView::updateLayout() {
    if (!heading) {
        return;
    }
    const int width = viewport()->width();
    const bool narrow = width < 570;
    const int gutter = narrow ? 16 : 32;
    hero->layout()->setContentsMargins(gutter, 16, gutter, 24);
    hero->setMinimumHeight(qBound(450, viewport()->height() * 3 / 5, 550));
    heading->setDirection(narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    heading->setStretch(1, narrow ? 0 : 1);
    heading->setSpacing(narrow ? Theme::metric("spaceMd") : Theme::metric("spaceXl"));
    const int posterWidth = narrow ? 136 : qBound(180, width / 4, 244);
    cover->setFixedSize(posterWidth, posterWidth * 3 / 2);
    const bool compactTitle = width < 840;
    if (title->property("compact").toBool() != compactTitle) {
        title->setProperty("compact", compactTitle);
        title->style()->unpolish(title);
        title->style()->polish(title);
        title->updateGeometry();
    }
    actions->setContentsMargins(gutter, 8, gutter, 16);
    actions->setDirection(width < 760 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    actions->setSpacing(Theme::metric(width < 760 ? "spaceMd" : "spaceXl"));
    actionControls->setDirection(width < 400 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    const bool stacked = width < 900;
    columns->setDirection(stacked ? QBoxLayout::BottomToTop : QBoxLayout::LeftToRight);
    columns->setStretch(0, stacked ? 0 : 3);
    columns->setStretch(2, stacked ? 0 : 1);
    columns->setSpacing(Theme::metric(stacked ? "spaceXl" : "spaceMd"));
    columns->setContentsMargins(gutter, 16, gutter, 24);
    detailsColumn->setMinimumWidth(stacked ? 0 : 224);
    updateColumnDivider();
}

void MediaDetailView::updateColumnDivider() {
    columnDivider->setVisible(columns->direction() == QBoxLayout::LeftToRight
        && !primaryColumn->isHidden() && !detailsColumn->isHidden());
}

void MediaDetailView::setRating(const std::optional<MediaRating> value) {
    savedRating = value;
    rating->setCurrentIndex(value ? rating->findData(static_cast<int>(*value)) : 0);
}

void MediaDetailView::updateNote() {
    const bool hasNote = !media.personalNotes.isEmpty();
    noteText->setText(media.personalNotes);
    noteSection->setVisible(hasNote);
    detailsColumn->setVisible(!metadataSection->isHidden() || !keywordSection->isHidden() || hasNote);
    updateColumnDivider();
    const QString label = hasNote ? QStringLiteral("Notiz bearbeiten") : QStringLiteral("Notiz hinzufügen");
    noteButton->setText(label);
    noteButton->setToolTip(label);
    noteButton->setAccessibleName(label);
    noteButton->setIcon(Icons::get(hasNote ? Icons::Edit : Icons::QuillPen));
}

void MediaDetailView::openNoteDialog(ApiClient &apiClient) {
    QDialog dialog(this);
    dialog.setWindowTitle(noteButton->text());
    auto *layout = new QVBoxLayout(&dialog);
    auto *editor = new QPlainTextEdit(media.personalNotes, &dialog);
    editor->setAccessibleName("Persönliche Notiz");
    layout->addWidget(editor);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (!media.personalNotes.isEmpty()) {
        auto *remove = buttons->addButton("Notiz entfernen", QDialogButtonBox::DestructiveRole);
        connect(remove, &QPushButton::clicked, &dialog, [editor, &dialog] {
            editor->clear();
            dialog.accept();
        });
    }
    prepareFormDialog(dialog, *buttons);
    editor->setFocus();
    if (dialog.exec() != QDialog::Accepted || editor->toPlainText() == media.personalNotes) {
        return;
    }

    personalEntityId = media.entityId;
    pendingNotes = editor->toPlainText();
    const QJsonValue value = pendingNotes.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(pendingNotes);
    personalRequestId = apiClient.updateMediaPersonalData(media.entityId, {{"personal_notes", value}});
    noteButton->setEnabled(false);
}

void MediaDetailView::updateKeywords() {
    const bool showAll = moreKeywords->isChecked();
    const qsizetype count = showAll ? media.keywords.size()
        : qMin<qsizetype>(media.keywords.size(), KEYWORD_PREVIEW);
    setTags(*keywords, media.keywords, "mediaKeyword", count);
    moreKeywords->setVisible(media.keywords.size() > KEYWORD_PREVIEW);
    moreKeywords->setText(showAll ? "Weniger Keywords anzeigen"
        : QString("Alle %1 Keywords anzeigen").arg(media.keywords.size()));
}

void MediaDetailView::updateMetadata() {
    while (metadata->rowCount() > 0) {
        metadata->removeRow(0);
    }
    const auto add = [this](const QString &caption, const QString &value) {
        if (value.isEmpty()) {
            return;
        }
        auto *key = new QLabel(caption, metadataSection);
        key->setObjectName("mediaFieldLabel");
        auto *label = mediaText(value, metadataSection);
        label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        metadata->addRow(key, label);
    };
    if (media.originalTitle != media.displayTitle()) {
        add("Originaltitel", media.originalTitle);
    }
    add(media.mediaType == "tv" ? "Serienstart" : "Erscheinungsdatum", media.releaseDate.toString("dd.MM.yyyy"));
    add("Veröffentlichungsstatus", productionLabel(media.productionStatus));
    const auto language = QLocale::codeToLanguage(media.originalLanguage);
    add("Originalsprache", language == QLocale::AnyLanguage
        ? media.originalLanguage : QLocale::languageToString(language));
    add("Produktionsländer", media.productionCountries.join(", "));
    add("Produktionsstudios", media.productionCompanies.join(", "));
    add("Sender", media.networks.join(", "));
    add("Genres", media.genres.join(", "));
    metadataSection->setVisible(metadata->rowCount() > 0);
}
