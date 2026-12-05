#include "TrackInformationDialog.h"

#include "../api/ApiClient.h"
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
#include <QScrollArea>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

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
    QFrame#trackInformationDivider { background: ${borderSubtle}; }
)";

void addSectionHeading(QBoxLayout &layout, const QString &text) {
    auto *divider = new QFrame(layout.parentWidget());
    divider->setObjectName("trackInformationDivider");
    divider->setFixedHeight(Theme::metric("borderWidth"));
    layout.addWidget(divider);
    auto *heading = new QLabel(text, layout.parentWidget());
    heading->setObjectName("trackInformationHeading");
    layout.addWidget(heading);
}

void addRow(QFormLayout &form, const QString &caption, QWidget *field) {
    form.addRow(caption, field);
    form.labelForField(field)->setProperty("formLabel", true);
}

QFormLayout *addForm(QBoxLayout &sections) {
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignLeft);
    form->setHorizontalSpacing(Theme::metric("spaceMd"));
    sections.addLayout(form);
    return form;
}

QComboBox *addOptions(QFormLayout &form, const QString &caption, const QString &emptyLabel,
                      const std::vector<TrackOption> &options, const std::optional<int> selectedId) {
    auto *combo = new QComboBox(form.parentWidget());
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setFixedHeight(Theme::metric("formFieldHeight"));
    if (!emptyLabel.isEmpty()) {
        combo->addItem(emptyLabel);
    }
    for (const auto &option : options) {
        combo->addItem(option.title, option.id);
    }
    if (selectedId) {
        combo->setCurrentIndex(qMax(0, combo->findData(*selectedId)));
    }
    addRow(form, caption, combo);
    return combo;
}

QLabel *linkLabel(QWidget *parent, const QString &text, const QUrl &url) {
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setText(text.isEmpty() ? QStringLiteral("—") : text);
    if (!text.isEmpty() && url.isValid() && url.scheme() == "https") {
        label->setTextFormat(Qt::RichText);
        label->setText(QString("<a href=\"%1\">%2</a>")
                           .arg(url.toString(QUrl::FullyEncoded).toHtmlEscaped(), text.toHtmlEscaped()));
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
    : QDialog(parent) {
    setWindowTitle("Track bearbeiten");
    resize(800, 800);
    auto *layout = new QVBoxLayout(this);

    auto *scroll = new QScrollArea(this);
    scroll->setObjectName("trackInformationScroll");
    scroll->viewport()->setObjectName("trackInformationViewport");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    layout->addWidget(scroll, 1);
    auto *body = new QWidget(scroll);
    body->setObjectName("trackInformationContent");
    auto *sections = new QVBoxLayout(body);
    sections->setContentsMargins(0, 0, Theme::metric("spaceSm"), 0);
    sections->setSpacing(Theme::metric("spaceSm"));
    scroll->setWidget(body);

    auto *titles = addForm(*sections);

    auto *title = new QLineEdit(details.fields.title, body);
    title->setProperty("formField", true);
    title->setFixedHeight(Theme::metric("formFieldHeight"));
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
    flags->setSpacing(Theme::metric("spaceXs"));
    columns->addLayout(flags, 1);
    std::array<QCheckBox *, trackResearchTaskOptions.size()> researchChecks;
    for (size_t index = 0; index < trackResearchTaskOptions.size(); ++index) {
        const auto &option = trackResearchTaskOptions[index];
        auto *checkBox = new QCheckBox(option.label, body);
        checkBox->setChecked(details.fields.researchTasks.*option.enabled);
        flags->addWidget(checkBox);
        researchChecks[index] = checkBox;
    }
    flags->addStretch();

    addSectionHeading(*sections, "Klassifikation");
    auto *classificationForm = addForm(*sections);
    auto *classificationRating = addOptions(*classificationForm, "&Klassifikationssicherheit", {},
                                            details.genreClassificationRatings,
                                            details.fields.genreClassificationRatingId);
    auto *genres = new GenreSelector(details.genres, details.fields.genreIds, body);
    sections->addWidget(genres);
    const auto syncClassificationRating = [genres, classificationRating] {
        const bool hasGenres = !genres->selectedGenreIds().empty();
        if (!hasGenres) {
            classificationRating->setCurrentIndex(classificationRating->findData(unclassifiedRatingId));
        }
        classificationRating->setEnabled(hasGenres);
    };
    connect(genres, &GenreSelector::selectionChanged, this, syncClassificationRating);
    syncClassificationRating();

    sections->addStretch();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Close, this);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    save->setEnabled(!title->text().trimmed().isEmpty());
    buttons->button(QDialogButtonBox::Close)->setText("Schließen");
    prepareFormDialog(*this, *buttons);
    for (auto *form : {titles, metadata, classificationForm}) {
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    }
    setStyleSheet(styleSheet() + Theme::style(dialogStyle));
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
    connect(buttons, &QDialogButtonBox::accepted, this, [this, &apiClient, id, title, rating, language, variant,
                                                       parentTrack, genres, classificationRating, researchChecks] {
        TrackResearchTasks researchTasks;
        for (size_t index = 0; index < trackResearchTaskOptions.size(); ++index) {
            researchTasks.*trackResearchTaskOptions[index].enabled = researchChecks[index]->isChecked();
        }
        const TrackEditFields fields{
            .title = title->text().trimmed(),
            .ratingId = selectedId(*rating),
            .genreClassificationRatingId = classificationRating->currentData().toInt(),
            .languageId = selectedId(*language),
            .variantId = selectedId(*variant),
            .parentTrackId = selectedId(*parentTrack),
            .researchTasks = researchTasks,
            .genreIds = genres->selectedGenreIds(),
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

void TrackInformationDialog::reject() {
    if (isEnabled()) {
        QDialog::reject();
    }
}
