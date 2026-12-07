#include "TrackInformationDialog.h"

#include "../api/ApiClient.h"
#include "ContextMenuStyle.h"
#include "DialogUtils.h"
#include "GenreSelector.h"
#include "Theme.h"
#include "TrackResearchUi.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

#include <utility>

namespace {
constexpr int unclassifiedRatingId = 0;

constexpr auto dialogStyle = R"(
    QScrollArea#trackInformationScroll,
    QWidget#trackInformationViewport,
    QWidget#trackInformationContent { background: transparent; }
    QLabel#trackInformationHeading {
        font-size: ${fontTitle}px;
        font-weight: ${fontWeightEmphasis};
    }
    QLabel#trackInformationClassificationError { color: ${error}; }
    QLabel#trackInformationFlags,
    QLabel#trackInformationLink {
        color: ${textSecondary};
        font-size: ${fontCaption}px;
    }
    QLabel#trackInformationFlags { font-weight: ${fontWeightEmphasis}; }
    QLineEdit[formField="true"] {
        background: ${surfaceRaised};
        border-color: ${borderSubtle};
    }
)";

void addRow(QFormLayout &form, const QString &caption, QWidget *field) {
    form.addRow(caption, field);
    form.labelForField(field)->setProperty("formLabel", true);
}

QFormLayout *addForm(QBoxLayout &sections) {
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setHorizontalSpacing(Theme::metric("spaceMd"));
    sections.addLayout(form);
    return form;
}

QComboBox *createOptions(QWidget *parent, const QString &emptyLabel, const std::vector<TrackOption> &options,
                         const std::optional<int> selectedId) {
    auto *combo = new QComboBox(parent);
    combo->setProperty(compactComboBoxProperty, true);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setFixedHeight(Theme::metric("compactFieldHeight"));
    if (!emptyLabel.isEmpty()) {
        combo->addItem(emptyLabel);
    }
    for (const auto &option : options) {
        combo->addItem(option.title, option.id);
    }
    if (selectedId) {
        combo->setCurrentIndex(qMax(0, combo->findData(*selectedId)));
    }
    return combo;
}

QComboBox *addOptions(QFormLayout &form, const QString &caption, const QString &emptyLabel,
                      const std::vector<TrackOption> &options, const std::optional<int> selectedId) {
    auto *combo = createOptions(form.parentWidget(), emptyLabel, options, selectedId);
    addRow(form, caption, combo);
    return combo;
}

QLabel *linkLabel(QWidget *parent, const QString &text, const QUrl &url) {
    auto *label = new QLabel(parent);
    label->setObjectName("trackInformationLink");
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setText(text.isEmpty() ? QStringLiteral("—") : text);
    if (!text.isEmpty() && url.isValid() && url.scheme() == "https") {
        label->setTextFormat(Qt::RichText);
        label->setText(QString("<a href=\"%1\" style=\"color: %2;\">%3</a>")
                           .arg(url.toString(QUrl::FullyEncoded).toHtmlEscaped(),
                                Theme::value("textSecondary"), text.toHtmlEscaped()));
        label->setTextInteractionFlags(Qt::TextBrowserInteraction);
        label->setOpenExternalLinks(true);
    }
    return label;
}

std::optional<int> selectedId(const QComboBox &combo) {
    const QVariant data = combo.currentData();
    return data.isValid() ? std::optional{data.toInt()} : std::nullopt;
}
}

TrackInformationDialog::TrackInformationDialog(ApiClient &apiClient, const int id, const TrackEditDetails &details,
                                               QWidget *parent)
    : QDialog(parent), scroll(new QScrollArea(this)) {
    setWindowTitle("Track bearbeiten");
    resize(800, height());
    auto *contentLayout = new QVBoxLayout(this);

    scroll->setObjectName("trackInformationScroll");
    scroll->viewport()->setObjectName("trackInformationViewport");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    contentLayout->addWidget(scroll, 1);
    auto *body = new QWidget(scroll);
    body->setObjectName("trackInformationContent");
    auto *sections = new QVBoxLayout(body);
    sections->setContentsMargins(0, 0, Theme::metric("spaceSm"), 0);
    sections->setSpacing(Theme::metric("spaceLg"));

    auto *titles = addForm(*sections);

    auto *title = new QLineEdit(details.fields.title, body);
    addRow(*titles, "&Anzeigetitel", title);

    QUrl videoUrl("https://www.youtube.com/watch");
    QUrlQuery videoQuery;
    videoQuery.addQueryItem("v", details.youtubeId);
    videoUrl.setQuery(videoQuery);
    addRow(*titles, "Originaltitel", linkLabel(body, details.originalTitle, videoUrl));
    addRow(*titles, "Kanalname", linkLabel(body, details.channelName, QUrl(details.channelUrl)));

    auto *columns = new QHBoxLayout;
    columns->setSpacing(Theme::metric("spaceXl"));
    sections->addLayout(columns);

    auto *metadata = addForm(*columns);
    columns->setStretch(0, 1);
    auto *rating = addOptions(*metadata, "&Bewertung", "Keine Bewertung", details.ratings, details.fields.ratingId);
    auto *language = addOptions(*metadata, "&Sprache", "Keine Sprache", details.languages, details.fields.languageId);
    auto *variant = addOptions(*metadata, "&Variante", "Keine Variante", details.variants, details.fields.variantId);
    auto *parentTrack = addOptions(*metadata, "&Parent-Track", "Kein Parent-Track",
                                   details.parentTracks, details.fields.parentTrackId);
    metadata->setRowVisible(parentTrack, variant->currentIndex() > 0);

    auto *flags = new QVBoxLayout;
    flags->setSpacing(Theme::metric("spaceSm"));
    columns->addLayout(flags, 1);
    auto *flagsHeading = new QLabel("Markierungen", body);
    flagsHeading->setObjectName("trackInformationFlags");
    flags->addWidget(flagsHeading);
    std::array<QCheckBox *, trackResearchTaskOptions.size()> researchChecks;
    for (size_t index = 0; index < trackResearchTaskOptions.size(); ++index) {
        const auto &option = trackResearchTaskOptions[index];
        auto *checkBox = new QCheckBox(option.label, body);
        checkBox->setChecked(details.fields.researchTasks.*option.enabled);
        flags->addWidget(checkBox);
        researchChecks[index] = checkBox;
    }
    flags->addStretch();

    auto *classification = new QVBoxLayout;
    classification->setSpacing(10);
    sections->addLayout(classification);
    auto *classificationHeader = new QHBoxLayout;
    classificationHeader->setSpacing(Theme::metric("spaceMd"));
    classification->addLayout(classificationHeader);
    auto *classificationHeading = new QLabel("&Klassifikation", body);
    classificationHeading->setObjectName("trackInformationHeading");
    classificationHeader->addWidget(classificationHeading, 0, Qt::AlignVCenter);
    auto *classificationRating = createOptions(body, {}, details.genreClassificationRatings,
                                               details.fields.genreClassificationRatingId);
    classificationRating->setProperty(roundedComboBoxProperty, true);
    classificationRating->setAccessibleName("Klassifikationssicherheit");
    classificationRating->setFixedHeight(36);
    classificationRating->setFixedWidth(176);
    classificationHeading->setBuddy(classificationRating);
    classificationHeader->addWidget(classificationRating, 0, Qt::AlignVCenter);
    auto *classificationError = new QLabel("Bitte wähle eine Klassifikationsstufe.", body);
    classificationError->setObjectName("trackInformationClassificationError");
    classificationError->setWordWrap(true);
    classificationError->hide();
    classificationHeader->addWidget(classificationError, 1, Qt::AlignVCenter);
    classificationHeader->addStretch();

    sections->addStretch();
    scroll->setWidget(body);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Close, this);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    save->setEnabled(!title->text().trimmed().isEmpty());
    buttons->button(QDialogButtonBox::Close)->setText("Schließen");
    prepareFormDialog(*this, *buttons);
    title->setFixedHeight(Theme::metric("compactFieldHeight"));

    auto *genres = new GenreSelector(details.genres, details.fields.genreIds, body);
    classification->addWidget(genres);
    const auto syncClassificationRating = [genres, classificationRating, classificationError] {
        const bool hasGenres = !genres->selectedGenreIds().empty();
        if (!hasGenres) {
            classificationRating->setCurrentIndex(classificationRating->findData(unclassifiedRatingId));
            classificationError->hide();
        }
        classificationRating->setEnabled(hasGenres);
    };
    connect(classificationRating, &QComboBox::currentIndexChanged, classificationError, &QLabel::hide);
    connect(genres, &GenreSelector::selectionChanged, this, syncClassificationRating);
    connect(genres, &GenreSelector::selectionChanged, this, [this, &apiClient, genres, id] {
        const quint64 revision = ++genreStatisticsRevision;
        apiClient.getGenreStatistics(id, genres->selectedGenreIds(), *genres,
                                     [this, genres, revision](std::vector<MusicGenre> updatedGenres) {
            if (revision == genreStatisticsRevision) {
                genres->setGenres(std::move(updatedGenres));
            }
        });
    });
    syncClassificationRating();

    contentLayout->setContentsMargins(Theme::metric("spaceXl"), Theme::metric("spaceLg"),
                                     Theme::metric("spaceXl"), Theme::metric("spaceLg"));
    QList<QWidget *> labels;
    for (auto *form : {titles, metadata}) {
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        for (int row = 0; row < form->rowCount(); ++row) {
            labels.append(form->itemAt(row, QFormLayout::LabelRole)->widget());
        }
    }
    setStyleSheet(styleSheet() + Theme::style(dialogStyle));
    int labelWidth = 0;
    for (auto *label : labels) {
        labelWidth = qMax(labelWidth, label->sizeHint().width());
    }
    for (auto *label : labels) {
        label->setMinimumWidth(labelWidth);
    }

    fitTimer.setSingleShot(true);
    connect(&fitTimer, &QTimer::timeout, this, &TrackInformationDialog::fitContents);
    body->installEventFilter(this);
    scroll->viewport()->installEventFilter(this);
    layout()->activate();
    fitContents();
    title->setFocus();

    connect(title, &QLineEdit::textChanged, this, [save](const QString &text) {
        save->setEnabled(!text.trimmed().isEmpty());
    });
    connect(variant, &QComboBox::currentIndexChanged, this, [metadata, parentTrack](const int index) {
        metadata->setRowVisible(parentTrack, index > 0);
        if (index == 0) {
            parentTrack->setCurrentIndex(0);
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &TrackInformationDialog::reject);
    const bool wasUnclassified = details.fields.genreClassificationRatingId == unclassifiedRatingId;
    connect(buttons, &QDialogButtonBox::accepted, this, [this, &apiClient, id, title, rating, language, variant,
                                                       parentTrack, genres, classificationRating, classificationError,
                                                       researchChecks, wasUnclassified] {
        const auto &genreIds = genres->selectedGenreIds();
        const int classificationRatingId = classificationRating->currentData().toInt();
        if (wasUnclassified && !genreIds.empty() && classificationRatingId == unclassifiedRatingId) {
            classificationError->show();
            scroll->ensureWidgetVisible(classificationRating);
            return;
        }

        TrackResearchTasks researchTasks;
        for (size_t index = 0; index < trackResearchTaskOptions.size(); ++index) {
            researchTasks.*trackResearchTaskOptions[index].enabled = researchChecks[index]->isChecked();
        }
        const TrackEditFields fields{
            .title = title->text().trimmed(),
            .ratingId = selectedId(*rating),
            .genreClassificationRatingId = classificationRatingId,
            .languageId = selectedId(*language),
            .variantId = selectedId(*variant),
            .parentTrackId = selectedId(*parentTrack),
            .researchTasks = researchTasks,
            .genreIds = genreIds,
        };
        setEnabled(false);
        apiClient.updateTrack(id, fields, [dialog = QPointer(this)](const bool saved) {
            if (!dialog) {
                return;
            }
            if (saved) {
                dialog->accept();
            } else {
                dialog->setEnabled(true);
            }
        });
    });
}

bool TrackInformationDialog::eventFilter(QObject *watched, QEvent *event) {
    if (watched == scroll->widget() && event->type() == QEvent::LayoutRequest) {
        fitTimer.start(0);
    } else if (watched == scroll->viewport() && event->type() == QEvent::Resize) {
        const auto *resize = static_cast<QResizeEvent *>(event);
        if (resize->size().width() != resize->oldSize().width()) {
            fitTimer.start(0);
        }
    }
    return QDialog::eventFilter(watched, event);
}

void TrackInformationDialog::fitContents() {
    const auto *contents = scroll->widget();
    const int contentWidth = qMax(scroll->maximumViewportSize().width(), contents->minimumSizeHint().width());
    const int contentHeight = contents->heightForWidth(contentWidth);
    const int chromeHeight = height() - scroll->viewport()->height();
    const QRect available = screen()->availableGeometry();
    resize(width(), qMin(contentHeight + chromeHeight, available.height() * 9 / 10));
    if (isVisible() && frameGeometry().bottom() > available.bottom()) {
        move(x(), qMax(available.top(), available.bottom() - frameGeometry().height() + 1));
    }
}

void TrackInformationDialog::reject() {
    if (isEnabled()) {
        QDialog::reject();
    }
}
