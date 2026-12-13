#include "DecisionJournalView.h"

#include "CommentUi.h"
#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "ExpansionButton.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "Theme.h"
#include "UiLocale.h"
#include "../api/ApiClient.h"
#include "resources/Icons.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <span>
#include <string_view>

namespace {
constexpr int SummaryRole = Qt::UserRole + 1;

enum class FieldKind { Markdown, Line, Percent, Date, Time };

struct Field {
    const char *key;
    const char *label;
    FieldKind kind = FieldKind::Markdown;
};

constexpr Field titleFields[] = {{"title", "Titel", FieldKind::Line}};
constexpr Field basisFields[] = {
    {"situation", "Ausgangssituation und Kontext"},
    {"motivation", "Motivation und Zielsetzung"},
    {"criteria", "Entscheidungskriterien"},
    {"constraints", "Rahmenbedingungen und Einschränkungen"},
    {"uncertainties", "Unsicherheiten und fehlende Informationen"},
    {"deadline", "Entscheidungsfrist", FieldKind::Date},
    {"emotional_state", "Persönliche und emotionale Verfassung"},
};
constexpr Field resolutionFields[] = {
    {"rationale", "Begründung"},
    {"accepted_drawbacks", "Bewusst akzeptierte Nachteile"},
    {"remaining_doubts", "Verbleibende Zweifel"},
};
constexpr Field alternativeFields[] = {
    {"name", "Bezeichnung", FieldKind::Line},
    {"description", "Beschreibung"},
    {"advantages", "Vorteile"},
    {"disadvantages", "Nachteile"},
    {"prerequisites", "Voraussetzungen"},
    {"risks", "Risiken"},
    {"opportunities", "Chancen"},
    {"short_term_consequences", "Kurzfristige Konsequenzen"},
    {"long_term_consequences", "Langfristige Konsequenzen"},
    {"opportunity_costs", "Opportunitätskosten"},
    {"reversibility", "Reversibilität"},
    {"personal_values", "Übereinstimmung mit persönlichen Werten"},
};
constexpr Field forecastFields[] = {
    {"expected_development", "Erwartete Entwicklung"},
    {"rationale", "Begründung"},
    {"probability", "Geschätzte Eintrittswahrscheinlichkeit", FieldKind::Percent},
    {"time_horizon", "Erwarteter Zeithorizont", FieldKind::Line},
};
constexpr Field evaluationFields[] = {
    {"actual_development", "Tatsächliche Entwicklung"},
    {"assessment", "Bewertung des Eintretens"},
    {"evaluated_at", "Bewertungszeitpunkt", FieldKind::Time},
};

using Choices = QList<std::pair<QString, QJsonValue>>;

const Choices statusChoices{
    {"In Abwägung", "deliberating"}, {"Zurückgestellt", "deferred"}, {"Entschieden", "decided"},
    {"Durch eine neue Entscheidung abgelöst", "superseded"}, {"Verworfen", "abandoned"},
};

Choices alternativeChoices(const QJsonArray &alternatives) {
    Choices choices{{"Keine Angabe", QJsonValue::Null}};
    for (const auto &value : alternatives) {
        const auto alternative = value.toObject();
        choices.emplaceBack(alternative["name"].toString(), alternative["id"]);
    }
    return choices;
}

QString choiceText(const Choices &choices, const QJsonValue &value) {
    const auto found = std::ranges::find(choices, value, &Choices::value_type::second);
    return found == choices.end() ? QString{} : found->first;
}

QDateTime dateTime(const QJsonValue &value) {
    return QDateTime::fromString(value.toString(), Qt::ISODateWithMs).toLocalTime();
}

QString timestamp(const QJsonValue &value) {
    return germanUiLocale().toString(dateTime(value), "dd.MM.yyyy, HH:mm");
}

QString deadlineText(const QJsonObject &decision) {
    const auto date = QDate::fromString(decision["deadline"].toString(), Qt::ISODate);
    return germanUiLocale().toString(date, "dd.MM.yyyy");
}

bool hasRecordedDecision(const QJsonObject &decision) {
    return decision["recorded_at"].isString();
}

Choices manualStatusChoices(const bool recorded) {
    auto choices = statusChoices;
    choices.removeIf([recorded](const Choices::value_type &choice) {
        const auto status = choice.second.toString();
        return status == "decided" || (recorded ? status == "deliberating" || status == "deferred"
                                                 : status == "superseded");
    });
    return choices;
}

QString statusSummary(const QJsonObject &decision, const bool showAllDates) {
    auto text = choiceText(statusChoices, decision["status"]);
    const bool recorded = hasRecordedDecision(decision);
    const auto deadline = deadlineText(decision);
    const auto decidedAt = dateTime(decision["decided_at"]);
    if (recorded && decidedAt.isValid()) {
        const auto date = germanUiLocale().toString(decidedAt, showAllDates ? "dd.MM.yyyy" : "dd.MM.yyyy, HH:mm");
        text += decision["status"].toString() == "decided" ? " am " + date : " · entschieden am " + date;
    }
    if ((showAllDates || !recorded) && !deadline.isEmpty()) text += " · Frist bis " + deadline;
    return text;
}

void setMarkdown(QTextDocument &document, const QString &source) {
    QTextDocument::MarkdownFeatures features = QTextDocument::MarkdownDialectGitHub;
    features |= QTextDocument::MarkdownNoHTML;
    document.setMarkdown(source, features);
}

QString markdownSummary(const QString &source) {
    QTextDocument document;
    setMarkdown(document, source);
    return document.toPlainText().simplified();
}

QLabel *textLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

QLabel *markdownLabel(const QString &text, QWidget *parent) {
    auto *label = textLabel({}, parent);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    label->setTextFormat(Qt::RichText);
    QTextDocument document;
    setMarkdown(document, text);
    label->setText(document.toHtml());
    return label;
}

QScrollArea *scrollPage(QWidget *parent, QWidget *&content) {
    auto *scroll = new QScrollArea(parent);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    content = new QWidget(scroll);
    scroll->setWidget(content);
    return scroll;
}

QPushButton *actionButton(QBoxLayout &layout, const QString &text, const std::function<void()> &action) {
    auto *button = new QPushButton(text, layout.parentWidget());
    QObject::connect(button, &QPushButton::clicked, button, action);
    layout.addWidget(button);
    return button;
}

QString fieldText(const QJsonObject &data, const Field &field) {
    const QJsonValue value = data[field.key];
    if (value.isNull() || value.isUndefined()) return {};
    if (field.kind == FieldKind::Percent) return QString::number(value.toInt()) + " %";
    if (field.kind == FieldKind::Date) return germanUiLocale().toString(QDate::fromString(value.toString(), Qt::ISODate));
    if (field.kind == FieldKind::Time) return timestamp(value);
    return value.toString();
}

bool hasFields(const QJsonObject &data, const std::span<const Field> fields) {
    return std::ranges::any_of(fields, [&data](const Field &field) {
        return !fieldText(data, field).trimmed().isEmpty();
    });
}

void showFields(QVBoxLayout &layout, const QJsonObject &data, const std::span<const Field> fields) {
    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setHorizontalSpacing(Theme::metric("spaceLg"));
    grid->setVerticalSpacing(Theme::metric("spaceMd"));
    int row = 0;
    auto *parent = layout.parentWidget();
    for (const auto &field : fields) {
        const auto text = fieldText(data, field);
        if (text.trimmed().isEmpty()) continue;
        auto *caption = textLabel(field.label, parent);
        caption->setMaximumWidth(200);
        caption->setStyleSheet(Theme::style("color: ${textSecondary}; font-weight: ${fontWeightEmphasis};"));
        auto *value = field.kind == FieldKind::Markdown ? markdownLabel(text, parent) : textLabel(text, parent);
        grid->addWidget(caption, row, 0, Qt::AlignTop);
        grid->addWidget(value, row++, 1, Qt::AlignTop);
    }
    if (row) layout.addLayout(grid);
    else delete grid;
}

void addDivider(QVBoxLayout &layout) {
    auto *line = new QFrame(layout.parentWidget());
    line->setFixedHeight(Theme::metric("borderWidth"));
    line->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    layout.addWidget(line);
}

QHBoxLayout &addSectionHeading(QVBoxLayout &layout, const QString &title) {
    auto *row = new QHBoxLayout;
    layout.addLayout(row);
    auto *label = textLabel(title, layout.parentWidget());
    label->setStyleSheet(Theme::style("font-size: ${fontTitle}px; font-weight: ${fontWeightEmphasis};"));
    row->addWidget(label, 1);
    return *row;
}

ElidedLabel *summaryLabel(const QString &text, QWidget *parent) {
    auto *label = new ElidedLabel(text, parent);
    label->setStyleSheet(Theme::style("color: ${textSecondary};"));
    label->setToolTip(text);
    return label;
}

class DecisionListDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {0, 52}; }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        paintListItemState(*painter, option.rect, option);
        const int inset = Theme::metric("spaceXl");
        auto line = option.rect.adjusted(inset, Theme::metric("spaceXs"), -inset, -Theme::metric("spaceXs"));
        line.setHeight(line.height() / 2);
        auto font = option.font;
        font.setPixelSize(Theme::metric("fontBody"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(option.palette.text().color());
        painter->drawText(line, Qt::AlignVCenter,
                          QFontMetrics(font).elidedText(index.data().toString(), Qt::ElideRight, line.width()));
        line.translate(0, line.height());
        font.setPixelSize(Theme::metric("fontCaption"));
        font.setWeight(QFont::Normal);
        painter->setFont(font);
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(line, Qt::AlignVCenter, QFontMetrics(font).elidedText(
            index.data(SummaryRole).toString(), Qt::ElideRight, line.width()));
        painter->restore();
    }
};

class AlternativeCard final : public QPushButton {
public:
    AlternativeCard(const QString &name, const QStringList &summary, const bool chosen, QWidget *parent)
        : QPushButton(parent) {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(chosen ? name + " · Gewählte Alternative" : name);
        setAccessibleDescription(summary.join('\n'));
        setToolTip(name + (summary.isEmpty() ? QString{} : "\n" + summary.join('\n')));
        setProperty("chosen", chosen);
        setStyleSheet(Theme::style(R"(
            QPushButton { background: ${surfaceRaised}; border: 1px solid ${borderSubtle}; }
            QPushButton:hover { background: ${stateHover}; }
            QPushButton:checked { background: ${stateSelected}; }
            QPushButton[chosen="true"], QPushButton:focus { border-color: ${borderFocus}; }
        )"));
        auto *layout = new QVBoxLayout(this);
        layout->setSpacing(Theme::metric("spaceXs"));
        const auto label = [this, layout](const QString &text, const bool primary) {
            auto *result = summaryLabel(text, this);
            if (primary) result->setStyleSheet(Theme::style("font-weight: ${fontWeightEmphasis};"));
            result->setAttribute(Qt::WA_TransparentForMouseEvents);
            layout->addWidget(result);
        };
        label(chosen ? name + " · Gewählt" : name, true);
        for (const auto &line : summary) label(line, false);
        layout->addStretch(1);
    }

    QSize sizeHint() const override { return {260, 88}; }
    QSize minimumSizeHint() const override { return {0, sizeHint().height()}; }
};

QStringList alternativeSummary(const QJsonObject &alternative) {
    QStringList lines;
    for (const auto &field : std::span{alternativeFields}.subspan(1)) {
        const auto text = markdownSummary(alternative[field.key].toString());
        if (text.isEmpty()) continue;
        lines.append(field.key == std::string_view("description") ? text : QString(field.label) + " · " + text);
        if (lines.size() == 2) break;
    }
    return lines;
}

QString decisionPath(const int id) {
    return QStringLiteral("/%1").arg(id);
}

QString childPath(const int decisionId, const QString &section, const int childId = 0) {
    const auto path = decisionPath(decisionId) + '/' + section;
    return childId ? path + '/' + QString::number(childId) : path;
}

QString saveError(const int status) {
    return status == 409 ? QStringLiteral("Die Entscheidung hat sich geändert. Öffne sie erneut über die Liste.")
                         : QStringLiteral("Die Änderung konnte nicht gespeichert werden.");
}
}

class DecisionJournalForm final : public QDialog {
public:
    explicit DecisionJournalForm(const QString &title, QWidget *parent) : QDialog(parent) {
        setWindowTitle(title);
        layout = new QVBoxLayout(this);
        QWidget *content;
        scroll = scrollPage(this, content);
        fields = new QVBoxLayout(content);
        fields->setContentsMargins(0, 0, Theme::metric("spaceSm"), 0);
        fields->setAlignment(Qt::AlignTop);
        fields->setSpacing(Theme::metric("spaceLg"));
        layout->addWidget(scroll, 1);
        message = textLabel({}, this);
        message->hide();
        layout->addWidget(message);
        buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
        layout->addWidget(buttons);
        resize(620, 560);
        connect(buttons, &QDialogButtonBox::rejected, this, &DecisionJournalForm::reject);
    }

    QFormLayout &addSection(const QString &title = {}) {
        if (!title.isEmpty()) addSectionHeading(*fields, title);
        auto *form = new QFormLayout;
        form->setRowWrapPolicy(QFormLayout::WrapAllRows);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        fields->addLayout(form);
        return *form;
    }

    void addFields(QFormLayout &form, const QJsonObject &data, const std::span<const Field> fields) {
        for (const auto &field : fields) {
            addField(form, field, data[field.key]);
        }
    }

    void addChoice(QFormLayout &form, const QString &key, const QString &label,
                   const Choices &choices, const QJsonValue &value) {
        auto *combo = new QComboBox(form.parentWidget());
        for (const auto &[caption, choice] : choices) {
            combo->addItem(caption, QVariant::fromValue(choice));
            if (choice == value) combo->setCurrentIndex(combo->count() - 1);
        }
        form.addRow(label, combo);
        readers.append({key, [combo] { return combo->currentData().value<QJsonValue>(); }});
    }

    void addDecisionTime(QFormLayout &form) {
        auto *editor = new DateTimeButton("Entscheidungszeitpunkt", QDateTime::currentDateTime(), form.parentWidget());
        form.addRow("Entscheidungszeitpunkt", editor);
        readers.append({"decided_at", [editor] { return QJsonValue(editor->dateTime().toUTC().toString(Qt::ISODateWithMs)); }});
    }

    QJsonObject values() const {
        QJsonObject result;
        for (const auto &[key, read] : readers) result.insert(key, read());
        return result;
    }

    void explain(const QString &text) {
        layout->insertWidget(0, textLabel(text, this));
    }

    void setMessage(const QString &text) {
        message->setText(text);
        message->setVisible(!text.isEmpty());
    }

    void reject() override {
        if (buttons->isEnabled()) QDialog::reject();
    }

    QScrollArea *scroll;
    QDialogButtonBox *buttons;

private:
    void addField(QFormLayout &form, const Field &field, const QJsonValue &value) {
        auto *parent = form.parentWidget();
        switch (field.kind) {
        case FieldKind::Line: {
            auto *editor = new QLineEdit(value.toString(), parent);
            form.addRow(field.label, editor);
            readers.append({field.key, [editor] { return optionalText(editor->text()); }});
            break;
        }
        case FieldKind::Markdown: {
            auto *editor = new QPlainTextEdit(value.toString(), parent);
            editor->setFixedHeight(96);
            auto *label = textLabel(field.label, parent);
            label->setBuddy(editor);
            form.addRow(label, editor);
            readers.append({field.key, [editor] { return optionalText(editor->toPlainText()); }});
            break;
        }
        case FieldKind::Percent: {
            auto *editor = new QSpinBox(parent);
            editor->setRange(-1, 100);
            editor->setSpecialValueText("Keine Angabe");
            editor->setSuffix(" %");
            editor->setValue(value.toInt(-1));
            form.addRow(field.label, editor);
            readers.append({field.key, [editor] {
                return editor->value() < 0 ? QJsonValue(QJsonValue::Null) : QJsonValue(editor->value());
            }});
            break;
        }
        case FieldKind::Date:
        case FieldKind::Time: {
            const bool dateOnly = field.kind == FieldKind::Date;
            auto when = dateOnly ? QDateTime(QDate::fromString(value.toString(), Qt::ISODate), QTime(12, 0))
                                 : dateTime(value);
            auto *row = new QWidget(parent);
            auto *line = new QHBoxLayout(row);
            line->setContentsMargins(0, 0, 0, 0);
            auto *enabled = new QCheckBox("Angeben", row);
            enabled->setChecked(when.isValid());
            if (!when.isValid()) when = QDateTime::currentDateTime();
            auto *editor = new DateTimeButton(field.label, when, row,
                dateOnly ? DateTimeButton::Mode::Date : DateTimeButton::Mode::DateTime);
            editor->setEnabled(enabled->isChecked());
            connect(enabled, &QCheckBox::toggled, editor, &QWidget::setEnabled);
            line->addWidget(enabled);
            line->addWidget(editor, 1);
            form.addRow(field.label, row);
            readers.append({field.key, [enabled, editor, dateOnly] {
                if (!enabled->isChecked()) return QJsonValue(QJsonValue::Null);
                const auto when = editor->dateTime();
                return QJsonValue(dateOnly ? when.date().toString(Qt::ISODate)
                                          : when.toUTC().toString(Qt::ISODateWithMs));
            }});
            break;
        }
        }
    }

    static QJsonValue optionalText(const QString &text) {
        return text.trimmed().isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(text);
    }

    QVBoxLayout *layout;
    QVBoxLayout *fields;
    QLabel *message;
    QList<std::pair<QString, std::function<QJsonValue()>>> readers;
};

DecisionJournalView::DecisionJournalView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    pages = new QStackedWidget(this);
    layout->addWidget(pages);

    overview = new QWidget(pages);
    auto *overviewLayout = new QVBoxLayout(overview);
    overviewLayout->setContentsMargins(0, 0, 0, 0);
    listMessage = textLabel({}, overview);
    listMessage->hide();
    overviewLayout->addWidget(listMessage);
    list = new QListWidget(overview);
    list->setAccessibleName("Entscheidungen");
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    list->setMouseTracking(true);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setItemDelegate(new DecisionListDelegate(list));
    overviewLayout->addWidget(list, 1);
    pages->addWidget(overview);

    detail = new QWidget(pages);
    auto *detailLayout = new QVBoxLayout(detail);
    detailLayout->setContentsMargins(0, 0, 0, 0);
    detailLayout->setSpacing(0);
    auto *header = new QWidget(detail);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(Theme::metric("spaceXl"), Theme::metric("spaceMd"),
                                     Theme::metric("spaceXl"), Theme::metric("spaceMd"));
    auto *back = new QToolButton(header);
    back->setIcon(Icons::get(Icons::ChevronLeft));
    back->setIconSize(Theme::iconSize("iconStandard"));
    back->setStyleSheet(Theme::style(Theme::flatToolButton));
    back->setAccessibleName("Zurück zur Liste");
    back->setToolTip("Zurück zur Liste");
    headerLayout->addWidget(back);
    connect(back, &QToolButton::clicked, this, &DecisionJournalView::showOverview);
    heading = textLabel({}, header);
    heading->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    heading->setStyleSheet(Theme::style("font-size: ${fontHeading}px; font-weight: ${fontWeightEmphasis};"));
    headerLayout->addWidget(heading, 1);
    statusLabel = textLabel({}, header);
    statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    statusLabel->setMaximumWidth(260);
    statusLabel->setStyleSheet(Theme::style("color: ${textSecondary};"));
    headerLayout->addWidget(statusLabel);
    recordButton = actionButton(*headerLayout, "Entscheidung treffen", [this] { recordDecision(currentDecision); });
    actionsButton = new QToolButton(header);
    actionsButton->setText("Aktionen");
    actionsButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    actionsButton->setPopupMode(QToolButton::InstantPopup);
    actionsMenu = new QMenu(actionsButton);
    actionsButton->setMenu(actionsMenu);
    headerLayout->addWidget(actionsButton);
    detailLayout->addWidget(header);
    addDivider(*detailLayout);
    detailMessage = textLabel({}, detail);
    detailMessage->setMargin(Theme::metric("spaceXl"));
    detailLayout->addWidget(detailMessage);
    QWidget *placeholder;
    detailScroll = scrollPage(detail, placeholder);
    detailLayout->addWidget(detailScroll, 1);
    pages->addWidget(detail);

    const auto openItem = [this](const QListWidgetItem *item) {
        const int id = item->data(Qt::UserRole).toInt();
        if (id != currentId) loadDecision(id);
    };
    connect(list, &QListWidget::itemClicked, this, openItem);
    connect(list, &QListWidget::itemActivated, this, openItem);
    connect(list, &QListWidget::customContextMenuRequested, this, &DecisionJournalView::showCommentMenu);
}

void DecisionJournalView::showOverview() {
    ++detailRequest;
    currentId = 0;
    pages->setCurrentWidget(overview);
    loadList();
}

void DecisionJournalView::createDecision() {
    openForm("Neue Entscheidung", {}, "POST", [](DecisionJournalForm &form) {
        form.addFields(form.addSection(), {}, titleFields);
        form.buttons->button(QDialogButtonBox::Save)->setText("Erstellen");
        form.resize(520, 200);
    }, {"title"}, true);
}

void DecisionJournalView::loadList() {
    const auto request = ++listRequest;
    apiClient.requestDecisionJournal({}, "GET", {}, *this,
        [this, request](const bool ok, int, const QJsonDocument &response) {
            if (request != listRequest) return;
            if (!ok || !response.isArray()) {
                listMessage->setText("Die Entscheidungen konnten nicht geladen werden.");
                listMessage->show();
                return;
            }
            const auto *selected = list->currentItem();
            const int selectedId = selected ? selected->data(Qt::UserRole).toInt() : 0;
            const int scroll = list->verticalScrollBar()->value();
            list->clear();
            const auto decisions = response.array();
            listMessage->setText("Noch keine Entscheidungen vorhanden.");
            listMessage->setVisible(decisions.isEmpty());
            for (const auto &value : decisions) {
                const auto decision = value.toObject();
                const auto title = decision["title"].toString();
                const auto summary = statusSummary(decision, true);
                const auto id = decision["entity_id"].toInt();
                auto *item = new QListWidgetItem(title, list);
                item->setData(Qt::UserRole, id);
                item->setData(SummaryRole, summary);
                item->setData(Qt::AccessibleTextRole, title + "\n" + summary);
                item->setToolTip(title + "\n" + summary);
                if (id == selectedId) list->setCurrentItem(item);
            }
            list->doItemsLayout();
            list->verticalScrollBar()->setValue(scroll);
        });
}

void DecisionJournalView::showCommentMenu(const QPoint &position) {
    const auto *item = list->itemAt(position);
    if (!item) return;

    const int id = item->data(Qt::UserRole).toInt();
    const auto title = item->text();
    QMenu menu(this);
    const auto *comments = menu.addAction(Icons::get(Icons::Comments), "Kommentare");
    if (menu.exec(list->viewport()->mapToGlobal(position)) != comments) return;
    openComments(id, title);
}

void DecisionJournalView::openComments(const int id, const QString &title) {
    apiClient.getEntityComments(id, *this, [this, id, title](std::vector<Comment> values) {
        showCommentsDialog(this, apiClient, id, "Kommentare – " + title, values);
    });
}

void DecisionJournalView::loadDecision(const int id) {
    const auto request = ++detailRequest;
    if (id != currentId) {
        expandedAlternativeId = 0;
        expandedForecasts.clear();
        currentDecision = {};
        heading->clear();
        statusLabel->clear();
        actionsButton->hide();
        recordButton->hide();
        detailScroll->hide();
        detailScroll->verticalScrollBar()->setValue(0);
        detailMessage->setText("Entscheidung wird geladen …");
        detailMessage->show();
    }
    currentId = id;
    pages->setCurrentWidget(detail);
    apiClient.requestDecisionJournal(decisionPath(id), "GET", {}, *this,
        [this, request](const bool ok, int, const QJsonDocument &response) {
            if (request != detailRequest) return;
            if (!ok || !response.isObject()) {
                detailMessage->setText("Die Entscheidung konnte nicht geladen werden.");
                detailMessage->show();
                return;
            }
            showDecision(response.object());
        });
}

void DecisionJournalView::showDecision(const QJsonObject &decision) {
    currentDecision = decision;
    const bool recorded = hasRecordedDecision(decision);
    const auto title = decision["title"].toString();
    const auto alternatives = decision["alternatives"].toArray();
    const auto forecasts = decision["forecasts"].toArray();
    const int chosenId = recorded ? decision["selected_alternative_id"].toInt() : 0;
    heading->setText(title);
    statusLabel->setText(statusSummary(decision, false));
    detailMessage->hide();
    recordButton->setVisible(!recorded);

    const int id = currentId;
    actionsMenu->clear();
    if (!recorded) {
        actionsMenu->addAction(Icons::get(Icons::Edit), "Entwurf bearbeiten", this,
                               [this, decision] { editDraft(decision); });
        if (alternatives.isEmpty()) {
            actionsMenu->addAction(Icons::get(Icons::Add), "Alternative hinzufügen", this,
                                   [this] { editChild("alternatives"); });
        }
    }
    if (forecasts.isEmpty()) {
        actionsMenu->addAction(Icons::get(Icons::Add), "Prognose hinzufügen", this,
                               [this] { editChild("forecasts"); });
    }
    actionsMenu->addAction("Status ändern", this, [this, decision] { editStatus(decision); });
    actionsMenu->addAction(Icons::get(Icons::Comments), "Kommentare", this,
                           [this, id, title] { openComments(id, title); });
    actionsButton->show();

    const int scroll = detailScroll->verticalScrollBar()->value();
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    const int margin = Theme::metric("spaceXl");
    layout->setContentsMargins(margin, Theme::metric("spaceLg"), margin, margin);
    layout->setSpacing(Theme::metric("spaceMd"));

    auto basis = decision;
    if (!recorded) basis.remove("deadline");
    if (hasFields(basis, basisFields)) {
        addSectionHeading(*layout, "Entscheidungsfindung");
        showFields(*layout, basis, basisFields);
    }

    if (!alternatives.isEmpty()) showAlternatives(*layout, alternatives, recorded, chosenId);

    if (recorded) {
        auto resolution = decision;
        if (chosenId) {
            resolution["chosen_name"] = choiceText(alternativeChoices(alternatives), decision["selected_alternative_id"]);
        }
        constexpr Field displayedResolution[] = {
            {"chosen_name", "Gewählte Alternative", FieldKind::Line},
            resolutionFields[0], resolutionFields[1], resolutionFields[2],
        };
        if (hasFields(resolution, displayedResolution)) {
            if (layout->count()) addDivider(*layout);
            addSectionHeading(*layout, "Beschluss");
            showFields(*layout, resolution, displayedResolution);
        }
    }

    if (!forecasts.isEmpty()) showForecasts(*layout, forecasts, recorded);
    layout->addStretch(1);
    detailScroll->setWidget(content);
    detailScroll->show();
    layout->activate();
    detailScroll->verticalScrollBar()->setValue(scroll);
}

void DecisionJournalView::showAlternatives(QVBoxLayout &layout, const QJsonArray &alternatives,
                                           const bool recorded, const int chosenId) {
    if (layout.count()) addDivider(layout);
    auto &heading = addSectionHeading(layout, "Alternativen");
    if (!recorded) actionButton(heading, "Alternative hinzufügen", [this] { editChild("alternatives"); });

    auto *parent = layout.parentWidget();
    auto *cards = new QWidget(parent);
    auto *flow = new FlowLayout(cards);
    flow->setSpacing(Theme::metric("spaceMd"));
    layout.addWidget(cards);
    auto *group = new QButtonGroup(cards);
    group->setExclusive(false);

    for (const auto &value : alternatives) {
        const auto alternative = value.toObject();
        const int id = alternative["id"].toInt();
        const auto name = alternative["name"].toString();
        const auto summary = alternativeSummary(alternative);
        auto *card = new AlternativeCard(name, summary, id == chosenId, cards);
        flow->addWidget(card);
        const auto fields = std::span{alternativeFields}.subspan(1);
        if (recorded && !hasFields(alternative, fields)) {
            card->setCheckable(false);
            card->unsetCursor();
            continue;
        }
        group->addButton(card, id);

        auto *panel = new QWidget(parent);
        auto *panelLayout = new QVBoxLayout(panel);
        panelLayout->setContentsMargins(0, 0, 0, 0);
        auto &panelHeading = addSectionHeading(*panelLayout, name);
        if (!recorded) {
            actionButton(panelHeading, "Bearbeiten", [this, alternative] { editChild("alternatives", alternative); });
            actionButton(panelHeading, "Entfernen", [this, id] { removeChild("alternatives", id); });
        }
        showFields(*panelLayout, alternative, fields);
        layout.addWidget(panel);
        connect(card, &QPushButton::toggled, panel, &QWidget::setVisible);
        card->setChecked(id == expandedAlternativeId);
        panel->setVisible(card->isChecked());
    }

    connect(group, &QButtonGroup::idClicked, this, [this, group](const int id) {
        expandedAlternativeId = group->button(id)->isChecked() ? id : 0;
        for (auto *button : group->buttons()) {
            if (group->id(button) != id) button->setChecked(false);
        }
    });
}

void DecisionJournalView::showForecasts(QVBoxLayout &layout, const QJsonArray &forecasts, const bool recorded) {
    if (layout.count()) addDivider(layout);
    auto &heading = addSectionHeading(layout, "Prognosen");
    actionButton(heading, "Prognose hinzufügen", [this] { editChild("forecasts"); });
    auto *parent = layout.parentWidget();

    for (qsizetype i = 0; i < forecasts.size(); ++i) {
        const auto forecast = forecasts[i].toObject();
        const int id = forecast["id"].toInt();
        const bool evaluated = forecast["evaluated_at"].isString();
        const bool expanded = expandedForecasts.contains(id);
        const auto expected = markdownSummary(forecast["expected_development"].toString());

        auto *row = new QHBoxLayout;
        auto *expand = new ExpansionButton(expected, expanded, parent);
        row->addWidget(expand, 0, Qt::AlignTop);
        auto *summary = new QVBoxLayout;
        summary->setSpacing(Theme::metric("spaceXs"));
        row->addLayout(summary, 1);
        layout.addLayout(row);

        auto *primary = new ElidedLabel(expected, parent);
        primary->setToolTip(expected);
        primary->setStyleSheet(Theme::style("font-weight: ${fontWeightEmphasis};"));
        summary->addWidget(primary);
        QStringList metadata;
        if (forecast["probability"].isDouble()) {
            metadata.append(QString::number(forecast["probability"].toInt()) + " % Wahrscheinlichkeit");
        }
        const auto horizon = forecast["time_horizon"].toString();
        if (!horizon.isEmpty()) metadata.append("Zeithorizont " + horizon);
        metadata.append(evaluated ? "Bewertet" : "Bewertung offen");
        summary->addWidget(summaryLabel(metadata.join(" · "), parent));

        const auto actual = markdownSummary(forecast["actual_development"].toString());
        if (!actual.isEmpty()) {
            auto *label = summaryLabel("Tatsächliche Entwicklung · " + actual, parent);
            summary->addWidget(label);
            label->setVisible(!expanded);
            connect(expand, &QToolButton::toggled, label, [label](const bool open) { label->setVisible(!open); });
        }

        auto *panel = new QWidget(parent);
        auto *panelLayout = new QVBoxLayout(panel);
        panelLayout->setContentsMargins(Theme::metric("spaceXl"), 0, 0, 0);
        auto data = forecast;
        auto created = timestamp(forecast["created_at"]);
        if (forecast["after_record"].toBool()) created += " · nach dem Beschluss";
        data["created_display"] = created;
        constexpr Field displayedForecast[] = {
            forecastFields[0], forecastFields[1], evaluationFields[0], evaluationFields[1], evaluationFields[2],
            {"created_display", "Erfasst am", FieldKind::Line},
        };
        showFields(*panelLayout, data, displayedForecast);
        auto *actions = new QHBoxLayout;
        panelLayout->addLayout(actions);
        actions->addStretch(1);
        if (!recorded && !evaluated) {
            actionButton(*actions, "Erwartung bearbeiten", [this, forecast] { editChild("forecasts", forecast); });
            actionButton(*actions, "Entfernen", [this, id] { removeChild("forecasts", id); });
        }
        actionButton(*actions, evaluated ? "Bewertung bearbeiten" : "Eintreten bewerten",
                     [this, forecast] { editChild("forecasts", forecast, true); });
        layout.addWidget(panel);
        panel->setVisible(expanded);
        connect(expand, &QToolButton::toggled, panel, &QWidget::setVisible);
        connect(expand, &QToolButton::toggled, this, [this, id](const bool open) {
            if (open) expandedForecasts.insert(id);
            else expandedForecasts.remove(id);
        });
        if (i + 1 < forecasts.size()) addDivider(layout);
    }
}

void DecisionJournalView::editDraft(const QJsonObject &decision) {
    openForm("Entwurf bearbeiten", decisionPath(currentId), "PUT", [decision](DecisionJournalForm &form) {
            auto &basis = form.addSection("Entscheidungsfindung");
            form.addFields(basis, decision, titleFields);
            form.addFields(basis, decision, basisFields);
            auto &resolution = form.addSection("Beschluss vorbereiten");
            const auto alternatives = decision["alternatives"].toArray();
            if (!alternatives.isEmpty()) {
                form.addChoice(resolution, "selected_alternative_id", "Gewählte Alternative",
                               alternativeChoices(alternatives), decision["selected_alternative_id"]);
            }
            form.addFields(resolution, decision, resolutionFields);
        }, {"title"}, true);
}

void DecisionJournalView::recordDecision(const QJsonObject &decision) {
    openForm("Entscheidung treffen", decisionPath(currentId) + "/record", "POST",
        [decision](DecisionJournalForm &form) {
            form.explain("Mit dem Beschluss wird die Entscheidung auf Entschieden gesetzt. "
                         "Der Beschluss und seine Grundlage werden schreibgeschützt.");
            auto &resolution = form.addSection();
            const auto alternatives = decision["alternatives"].toArray();
            if (!alternatives.isEmpty()) {
                form.addChoice(resolution, "selected_alternative_id", "Gewählte Alternative",
                               alternativeChoices(alternatives), decision["selected_alternative_id"]);
            }
            form.addFields(resolution, decision, resolutionFields);
            form.addDecisionTime(resolution);
            form.buttons->button(QDialogButtonBox::Save)->setText("Entscheidung treffen");
        }, {}, true);
}

void DecisionJournalView::editStatus(const QJsonObject &decision) {
    openForm("Status ändern", decisionPath(currentId) + "/status", "PUT", [decision](DecisionJournalForm &form) {
        form.addChoice(form.addSection(), "status", "Status", manualStatusChoices(hasRecordedDecision(decision)),
                       decision["status"]);
        form.resize(520, 200);
    }, {}, true);
}

void DecisionJournalView::editChild(const QString &section, const QJsonObject &entry, const bool evaluate) {
    const int id = entry["id"].toInt();
    const auto path = childPath(currentId, section, id);
    if (section == "alternatives") {
        openForm(id ? "Alternative bearbeiten" : "Alternative hinzufügen", path, id ? "PUT" : "POST",
            [entry](DecisionJournalForm &form) {
                form.addFields(form.addSection(), entry, alternativeFields);
            }, {"name"});
    } else if (section == "forecasts" && evaluate) {
        openForm("Eintreten bewerten", path + "/evaluation", "PUT", [entry](DecisionJournalForm &form) {
            if (!entry["evaluated_at"].isString()) {
                form.explain("Mit der ersten Bewertung wird die ursprüngliche Erwartung festgehalten.");
            }
            form.addFields(form.addSection(), entry, evaluationFields);
        }, {"actual_development", "assessment"});
    } else if (section == "forecasts") {
        openForm(id ? "Erwartung bearbeiten" : "Prognose hinzufügen", path, id ? "PUT" : "POST",
            [entry](DecisionJournalForm &form) {
                form.addFields(form.addSection(), entry, forecastFields);
            }, {"expected_development"});
    }
}

void DecisionJournalView::removeChild(const QString &section, const int id) {
    const auto prompt = section == "alternatives" ? "Diese Alternative entfernen?" : "Diese Prognose entfernen?";
    if (QMessageBox::question(this, "Eintrag entfernen", prompt) != QMessageBox::Yes) return;

    const int decisionId = currentId;
    detailScroll->setEnabled(false);
    apiClient.requestDecisionJournal(childPath(decisionId, section, id), "DELETE", {}, *this,
        [this, decisionId](const bool ok, const int status, const QJsonDocument &) {
            detailScroll->setEnabled(true);
            if (!ok) {
                QMessageBox::warning(this, "Eintrag entfernen", saveError(status));
                return;
            }
            if (currentId == decisionId) loadDecision(decisionId);
        });
}

void DecisionJournalView::openForm(const QString &title, const QString &path, const QByteArray &method,
                                   const std::function<void(DecisionJournalForm &)> &setup,
                                   const QStringList &required, const bool refreshList) {
    DecisionJournalForm form(title, this);
    setup(form);
    prepareFormDialog(form, *form.buttons, 520);
    const int decisionId = currentId;
    connect(form.buttons, &QDialogButtonBox::accepted, &form, [&] {
        const auto values = form.values();
        if (!required.isEmpty() && std::ranges::all_of(required, [&values](const QString &field) {
            return values[field].isNull();
        })) {
            form.setMessage(required.size() > 1 ? "Bitte trage die tatsächliche Entwicklung oder eine Bewertung ein."
                                                : "Bitte fülle das erforderliche Textfeld aus.");
            return;
        }
        form.setMessage({});
        form.buttons->setEnabled(false);
        form.scroll->setEnabled(false);
        apiClient.requestDecisionJournal(path, method, values, form,
            [this, &form, path, decisionId, refreshList](const bool ok, const int status, const QJsonDocument &response) {
                const int id = path.isEmpty() ? response.object()["id"].toInt() : decisionId;
                if (!ok || !id) {
                    form.setMessage(saveError(status));
                    form.buttons->setEnabled(true);
                    form.scroll->setEnabled(true);
                    return;
                }
                form.accept();
                if (refreshList) loadList();
                if (currentId == id) loadDecision(id);
            });
    });
    execDialog(form);
}
