#include "TrackInformationView.h"

#include "../api/ApiClient.h"
#include "GenreSelector.h"
#include "Theme.h"
#include "TrackResearchUi.h"
#include "resources/Icons.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QScrollArea>
#include <QShortcut>
#include <QToolButton>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace {
constexpr int unclassifiedRatingId = 0;

constexpr auto viewStyle = R"(
    QWidget#trackInformationView { background: ${surfaceBase}; }
    QFrame#trackInformationToolbar {
        background: ${surfaceRaised};
        border-bottom: ${borderWidth}px solid ${borderSubtle};
    }
    QScrollArea#trackInformationScroll,
    QWidget#trackInformationViewport,
    QWidget#trackInformationContent { background: transparent; }
    QLabel#trackInformationHeading {
        font-size: ${fontTitle}px;
        font-weight: ${fontWeightEmphasis};
    }
    QFrame#trackInformationDivider { background: ${borderSubtle}; }
    QToolButton#trackInformationAction {
        background: transparent;
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusMd}px;
        padding: 0;
    }
    QToolButton#trackInformationAction:hover:enabled { background: ${stateHover}; }
    QToolButton#trackInformationAction:pressed { background: ${statePressed}; }
    QToolButton#trackInformationAction:focus { border-color: ${borderFocus}; }
)";

void addHeading(QBoxLayout &layout, const QString &text) {
    auto *heading = new QLabel(text, layout.parentWidget());
    heading->setObjectName("trackInformationHeading");
    layout.addWidget(heading);
}

void addSectionHeading(QBoxLayout &layout, const QString &text) {
    auto *divider = new QFrame(layout.parentWidget());
    divider->setObjectName("trackInformationDivider");
    divider->setFixedHeight(Theme::metric("borderWidth"));
    layout.addSpacing(layout.spacing());
    layout.addWidget(divider);
    addHeading(layout, text);
}

QToolButton *addToolbarButton(QHBoxLayout &layout, const QString &name, const QIcon &icon) {
    auto *button = new QToolButton(layout.parentWidget());
    button->setObjectName("trackInformationAction");
    button->setAccessibleName(name);
    button->setToolTip(name);
    button->setIcon(icon);
    button->setIconSize(QSize(18, 18));
    button->setFixedSize(32, 32);
    layout.addWidget(button);
    return button;
}

void addRow(QFormLayout &form, const QString &caption, QWidget *field) {
    form.addRow(caption, field);
    form.labelForField(field)->setProperty("formLabel", true);
}

QFormLayout *addForm(QBoxLayout &sections) {
    auto *form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setLabelAlignment(Qt::AlignLeft);
    form->setHorizontalSpacing(Theme::metric("spaceMd"));
    form->setVerticalSpacing(Theme::metric("spaceSm"));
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

TrackInformationView::TrackInformationView(ApiClient &apiClient, const int id, const TrackEditDetails &details,
                                           QWidget *parent)
    : QWidget(parent) {
    setObjectName("trackInformationView");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(Theme::style(viewStyle) + Theme::style(Theme::formDialog));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
    auto *toolbar = new QFrame(this);
    toolbar->setObjectName("trackInformationToolbar");
    auto *actions = new QHBoxLayout(toolbar);
    actions->setContentsMargins(horizontal, vertical, horizontal, vertical);
    actions->setSpacing(Theme::metric("spaceXs"));
    addHeading(*actions, "Track bearbeiten");
    actions->addStretch();
    auto *save = addToolbarButton(*actions, "Speichern", Icons::get(Icons::Save));
    const QIcon flagIcon = Icons::get(Icons::Flag);
    const QIcon activeFlagIcon = Icons::get(Icons::Flag, Theme::color("warning"));
    auto *flag = addToolbarButton(*actions, "Überprüfung erforderlich",
                                  details.fields.needsReview ? activeFlagIcon : flagIcon);
    flag->setCheckable(true);
    flag->setChecked(details.fields.needsReview);
    connect(flag, &QToolButton::toggled, this, [flag, flagIcon, activeFlagIcon](const bool checked) {
        flag->setIcon(checked ? activeFlagIcon : flagIcon);
    });
    auto *close = addToolbarButton(*actions, "Schließen", Icons::get(Icons::Close));
    layout->addWidget(toolbar);

    auto *scroll = new QScrollArea(this);
    scroll->setObjectName("trackInformationScroll");
    scroll->viewport()->setObjectName("trackInformationViewport");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    layout->addWidget(scroll, 1);
    auto *content = new QWidget;
    content->setObjectName("trackInformationContent");
    auto *contentLayout = new QVBoxLayout(content);
    const int sectionGap = Theme::metric("spaceLg");
    contentLayout->setContentsMargins(horizontal, sectionGap, horizontal, sectionGap);
    contentLayout->setSpacing(0);
    scroll->setWidget(content);

    auto *body = new QWidget(content);
    body->setMaximumWidth(840);
    auto *sections = new QVBoxLayout(body);
    sections->setContentsMargins(0, 0, 0, 0);
    sections->setSpacing(vertical);

    auto *centered = new QHBoxLayout;
    centered->addStretch();
    centered->addWidget(body, 1);
    centered->addStretch();
    contentLayout->addLayout(centered);
    contentLayout->addStretch(1);

    auto *form = addForm(*sections);

    auto *title = new QLineEdit(details.fields.title, body);
    title->setProperty("formField", true);
    title->setFixedHeight(Theme::metric("formFieldHeight"));
    addRow(*form, "&Anzeigetitel", title);
    setFocusProxy(title);

    QUrl videoUrl("https://www.youtube.com/watch");
    QUrlQuery videoQuery;
    videoQuery.addQueryItem("v", details.youtubeId);
    videoUrl.setQuery(videoQuery);
    addRow(*form, "Originaltitel", linkLabel(body, details.originalTitle, videoUrl));
    addRow(*form, "Kanalname", linkLabel(body, details.channelName, QUrl(details.channelUrl)));
    auto *rating = addOptions(*form, "&Bewertung", "Keine Bewertung", details.ratings, details.fields.ratingId);
    auto *language = addOptions(*form, "&Sprache", "Keine Sprache", details.languages, details.fields.languageId);
    auto *variant = addOptions(*form, "&Variante", "Keine Variante", details.variants, details.fields.variantId);
    auto *parentTrack = addOptions(*form, "&Parent-Track", "Kein Parent-Track",
                                   details.parentTracks, details.fields.parentTrackId);
    form->setRowVisible(parentTrack, variant->currentIndex() > 0);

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

    addSectionHeading(*sections, "Rechercheaufgaben");
    std::array<QCheckBox *, trackResearchTaskOptions.size()> researchChecks;
    for (size_t index = 0; index < trackResearchTaskOptions.size(); ++index) {
        const auto &option = trackResearchTaskOptions[index];
        auto *checkBox = new QCheckBox(option.label, body);
        checkBox->setChecked(details.fields.researchTasks.*option.enabled);
        sections->addWidget(checkBox);
        researchChecks[index] = checkBox;
    }

    save->setEnabled(!title->text().trimmed().isEmpty());
    connect(title, &QLineEdit::textChanged, this, [save](const QString &text) {
        save->setEnabled(!text.trimmed().isEmpty());
    });
    connect(variant, &QComboBox::currentIndexChanged, this, [form, parentTrack](const int index) {
        form->setRowVisible(parentTrack, index > 0);
        if (index == 0) {
            parentTrack->setCurrentIndex(0);
        }
    });
    connect(close, &QToolButton::clicked, this, &TrackInformationView::finished);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, close, &QToolButton::click);
    connect(save, &QToolButton::clicked, this, [this, &apiClient, id, title, rating, language, variant,
                                               parentTrack, flag, genres, classificationRating, researchChecks] {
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
            .needsReview = flag->isChecked(),
            .researchTasks = researchTasks,
            .genreIds = genres->selectedGenreIds(),
        };
        setEnabled(false);
        apiClient.updateTrack(id, fields, [view = QPointer(this)](const bool saved) {
            if (!view) {
                return;
            }
            if (saved) {
                emit view->finished();
            } else {
                view->setEnabled(true);
            }
        });
    });
}
