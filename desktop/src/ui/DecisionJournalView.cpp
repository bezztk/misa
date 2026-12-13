#include "DecisionJournalView.h"

#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "Theme.h"
#include "UiLocale.h"
#include "WorkspaceSplitter.h"
#include "../api/ApiClient.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>
#include <span>

namespace {
enum class FieldKind { Markdown, Line, Percent, Date, Time };

struct Field {
    const char *key;
    const char *label;
    FieldKind kind = FieldKind::Markdown;
};

constexpr Field titleFields[] = {{"title", "Titel", FieldKind::Line}};
constexpr Field basisFields[] = {
    {"question", "Fragestellung"},
    {"situation", "Ausgangssituation und Kontext"},
    {"motivation", "Motivation und Zielsetzung"},
    {"criteria", "Entscheidungskriterien"},
    {"constraints", "Rahmenbedingungen und Einschränkungen"},
    {"assumptions", "Annahmen"},
    {"uncertainties", "Unsicherheiten und fehlende Informationen"},
    {"deadline", "Entscheidungsfrist", FieldKind::Date},
    {"emotional_state", "Persönliche und emotionale Verfassung"},
};
constexpr Field resolutionFields[] = {
    {"rationale", "Begründung"},
    {"decisive_factors", "Ausschlaggebende Faktoren"},
    {"accepted_drawbacks", "Bewusst akzeptierte Nachteile"},
    {"remaining_doubts", "Verbleibende Zweifel"},
    {"confidence", "Subjektive Entscheidungssicherheit", FieldKind::Percent},
    {"reconsideration_conditions", "Bedingungen für eine erneute Abwägung"},
    {"decided_at", "Entscheidungszeitpunkt", FieldKind::Time},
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
constexpr Field timelineFields[] = {
    {"occurred_at", "Zeitpunkt", FieldKind::Time},
    {"content", "Inhalt"},
};
constexpr Field retrospectiveFields[] = {
    {"reviewed_at", "Zeitpunkt", FieldKind::Time},
    {"actual_outcome", "Was ist tatsächlich eingetreten?"},
    {"assumption_review", "Welche Annahmen waren richtig oder falsch?"},
    {"overlooked", "Was habe ich übersehen?"},
    {"unexpected_consequences", "Welche unerwarteten Konsequenzen sind entstanden?"},
    {"decision_quality", "Wie gut war meine Entscheidungsfindung?"},
    {"outcome_satisfaction", "Wie zufrieden bin ich mit dem Ergebnis?"},
    {"would_decide_again", "Würde ich mit meinem heutigen Wissen erneut so entscheiden?"},
    {"lessons", "Was habe ich daraus gelernt?"},
};

using Choices = QList<std::pair<QString, QJsonValue>>;

Choices statusChoices(const bool recorded) {
    Choices choices{{"In Abwägung", "deliberating"}, {"Zurückgestellt", "deferred"}};
    if (recorded) {
        choices.emplaceBack("Entschieden", "decided");
        choices.emplaceBack("Durch eine neue Entscheidung abgelöst", "superseded");
    }
    choices.emplaceBack("Verworfen", "abandoned");
    return choices;
}

const Choices timelineChoices{
    {"Neue Erkenntnis", "insight"}, {"Veränderung der eigenen Position", "position_change"},
    {"Ereignis", "event"}, {"Beobachtung", "observation"}, {"Selbstreflexion", "self_reflection"},
    {"Unerwartete Konsequenz", "unexpected_consequence"}, {"Allgemeine Notiz", "note"},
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

QString markdownHtml(const QString &source) {
    QTextDocument document;
    QTextDocument::MarkdownFeatures features = QTextDocument::MarkdownDialectGitHub;
    features |= QTextDocument::MarkdownNoHTML;
    document.setMarkdown(source, features);
    return document.toHtml();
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
    label->setText(markdownHtml(text));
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

void showField(QVBoxLayout &layout, const QString &label, const QString &value, const bool markdown = false) {
    if (value.trimmed().isEmpty()) return;
    auto *caption = textLabel(label, layout.parentWidget());
    QFont font = caption->font();
    font.setBold(true);
    caption->setFont(font);
    layout.addWidget(caption);
    layout.addWidget(markdown ? markdownLabel(value, layout.parentWidget()) : textLabel(value, layout.parentWidget()));
}

void showFields(QVBoxLayout &layout, const QJsonObject &data, const std::span<const Field> fields) {
    for (const auto &field : fields) {
        const QJsonValue value = data[field.key];
        if (value.isNull() || value.isUndefined()) continue;
        QString text = value.toString();
        if (field.kind == FieldKind::Percent) text = QString::number(value.toInt()) + " %";
        if (field.kind == FieldKind::Date) text = germanUiLocale().toString(QDate::fromString(text, Qt::ISODate));
        if (field.kind == FieldKind::Time) text = timestamp(value);
        showField(layout, field.label, text, field.kind == FieldKind::Markdown);
    }
}

QVBoxLayout *entryGroup(QVBoxLayout &section, QString title) {
    // Group box titles interpret ampersands as mnemonics.
    auto *box = new QGroupBox(title.replace('&', "&&"), section.parentWidget());
    section.addWidget(box);
    return new QVBoxLayout(box);
}

QString decisionPath(const int id) {
    return QStringLiteral("/%1").arg(id);
}

QString childPath(const int decisionId, const QString &section, const int childId = 0) {
    const auto path = decisionPath(decisionId) + '/' + section;
    return childId ? path + '/' + QString::number(childId) : path;
}

QString saveError(const int status) {
    return status == 409 ? QStringLiteral("Der aktuelle Stand erlaubt diese Änderung nicht. Bitte aktualisieren.")
                         : QStringLiteral("Die Änderung konnte nicht gespeichert werden.");
}
}

class DecisionJournalForm final : public QDialog {
public:
    explicit DecisionJournalForm(const QString &title, QWidget *parent) : QDialog(parent) {
        setWindowTitle(title);
        layout = new QVBoxLayout(this);
        tabs = new QTabWidget(this);
        layout->addWidget(tabs, 1);
        preview = new QCheckBox("Markdown-Vorschau", this);
        preview->hide();
        layout->addWidget(preview);
        message = textLabel({}, this);
        message->hide();
        layout->addWidget(message);
        buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
        layout->addWidget(buttons);
        resize(620, 560);
        connect(buttons, &QDialogButtonBox::rejected, this, &DecisionJournalForm::reject);
    }

    QFormLayout &addPage(const QString &name) {
        QWidget *content;
        auto *page = scrollPage(tabs, content);
        tabs->addTab(page, name);
        tabs->tabBar()->setVisible(tabs->count() > 1);
        auto *form = new QFormLayout(content);
        form->setRowWrapPolicy(QFormLayout::WrapAllRows);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setContentsMargins(Theme::metric("spaceMd"), Theme::metric("spaceMd"),
                                 Theme::metric("spaceMd"), Theme::metric("spaceMd"));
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

    QTabWidget *tabs;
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
            auto *row = new QWidget(parent);
            auto *stack = new QVBoxLayout(row);
            stack->setContentsMargins(0, 0, 0, 0);
            auto *editor = new QPlainTextEdit(value.toString(), row);
            editor->setFixedHeight(96);
            auto *display = markdownLabel({}, row);
            display->setMinimumHeight(editor->height());
            display->setAlignment(Qt::AlignLeft | Qt::AlignTop);
            display->hide();
            stack->addWidget(editor);
            stack->addWidget(display);
            const auto update = [editor, display](const bool enabled) {
                if (enabled) display->setText(markdownHtml(editor->toPlainText()));
                display->setVisible(enabled);
                editor->setVisible(!enabled);
            };
            connect(preview, &QCheckBox::toggled, row, update);
            preview->show();
            auto *label = textLabel(field.label, parent);
            label->setBuddy(editor);
            form.addRow(label, row);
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
    QCheckBox *preview;
    QLabel *message;
    QList<std::pair<QString, std::function<QJsonValue()>>> readers;
};

DecisionJournalView::DecisionJournalView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *splitter = new WorkspaceSplitter(Qt::Horizontal, this);
    layout->addWidget(splitter);

    auto *overview = new QWidget(splitter);
    auto *overviewLayout = new QVBoxLayout(overview);
    auto *actions = new QHBoxLayout;
    overviewLayout->addLayout(actions);
    actionButton(*actions, "Neue Entscheidung", [this] {
        openForm("Neue Entscheidung", {}, "POST", [](DecisionJournalForm &form) {
            form.addFields(form.addPage("Entscheidung"), {}, titleFields);
            form.buttons->button(QDialogButtonBox::Save)->setText("Erstellen");
            form.resize(520, 200);
        }, {"title"}, true);
    });
    actionButton(*actions, "Aktualisieren", [this] { loadList(currentId); });
    listMessage = textLabel({}, overview);
    overviewLayout->addWidget(listMessage);
    list = new QListWidget(overview);
    list->setAccessibleName("Entscheidungen");
    list->setWordWrap(true);
    list->setStyleSheet(Theme::style(Theme::flatList));
    overviewLayout->addWidget(list, 1);

    auto *detail = new QWidget(splitter);
    auto *detailLayout = new QVBoxLayout(detail);
    heading = textLabel({}, detail);
    auto font = heading->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 1.25);
    heading->setFont(font);
    detailLayout->addWidget(heading);
    detailMessage = textLabel({}, detail);
    detailLayout->addWidget(detailMessage);
    tabs = new QTabWidget(detail);
    detailLayout->addWidget(tabs, 1);
    splitter->addWidget(overview);
    splitter->addWidget(detail);
    splitter->setCollapsible(0, false);
    splitter->setCollapsible(1, false);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({280, 760});

    connect(tabs, &QTabWidget::currentChanged, this, [this](const int index) { currentTab = index; });
    connect(list, &QListWidget::currentItemChanged, this, [this](const QListWidgetItem *item) {
        loadDecision(item ? item->data(Qt::UserRole).toInt() : 0);
    });
    clearDecision("Wähle eine Entscheidung aus oder lege eine neue an.");
    loadList(0);
}

void DecisionJournalView::loadList(const int preferredId) {
    const auto request = ++listRequest;
    const int previousId = currentId;
    apiClient.requestDecisionJournal({}, "GET", {}, *this,
        [this, request, preferredId, previousId](const bool ok, int, const QJsonDocument &response) {
            if (request != listRequest) return;
            if (!ok || !response.isArray()) {
                listMessage->setText("Die Entscheidungen konnten nicht geladen werden.");
                listMessage->show();
                return;
            }
            const QSignalBlocker block(list);
            const int desiredId = currentId == previousId ? preferredId : currentId;
            list->clear();
            const auto decisions = response.array();
            listMessage->setText("Noch keine Entscheidungen vorhanden.");
            listMessage->setVisible(decisions.isEmpty());
            for (const auto &value : decisions) {
                const auto decision = value.toObject();
                const auto status = choiceText(statusChoices(true), decision["status"]);
                const auto id = decision["entity_id"].toInt();
                auto *item = new QListWidgetItem(decision["title"].toString() + '\n' + status, list);
                item->setData(Qt::UserRole, id);
                if (id == desiredId) list->setCurrentItem(item);
            }
            if (!list->currentItem() && list->count()) list->setCurrentRow(0);
            loadDecision(list->currentItem() ? list->currentItem()->data(Qt::UserRole).toInt() : 0);
        });
}

void DecisionJournalView::loadDecision(const int id) {
    const auto request = ++detailRequest;
    if (id != currentId) currentTab = 0;
    currentId = id;
    clearDecision(id ? "Entscheidung wird geladen …" : "Wähle eine Entscheidung aus oder lege eine neue an.");
    if (!id) return;
    apiClient.requestDecisionJournal(decisionPath(id), "GET", {}, *this,
        [this, request](const bool ok, int, const QJsonDocument &response) {
            if (request != detailRequest) return;
            if (!ok || !response.isObject()) {
                clearDecision("Die Entscheidung konnte nicht geladen werden.");
                return;
            }
            showDecision(response.object());
        });
}

void DecisionJournalView::clearDecision(const QString &message) {
    const QSignalBlocker block(tabs);
    while (tabs->count()) {
        auto *page = tabs->widget(0);
        tabs->removeTab(0);
        page->deleteLater();
    }
    heading->hide();
    tabs->hide();
    detailMessage->setText(message);
    detailMessage->show();
}

void DecisionJournalView::showDecision(const QJsonObject &decision) {
    const QSignalBlocker block(tabs);
    const bool recorded = decision["recorded_at"].isString();
    const auto alternatives = decision["alternatives"].toArray();
    heading->setText(decision["title"].toString());
    heading->show();
    detailMessage->hide();

    const auto page = [this](const QString &title) {
        QWidget *content;
        auto *scroll = scrollPage(tabs, content);
        tabs->addTab(scroll, title);
        auto *layout = new QVBoxLayout(content);
        layout->setSpacing(Theme::metric("spaceMd"));
        return layout;
    };
    const auto row = [](QVBoxLayout &layout) {
        auto *group = new QWidget(layout.parentWidget());
        auto *actions = new QHBoxLayout(group);
        actions->setContentsMargins(0, 0, 0, 0);
        actions->addStretch(1);
        layout.addWidget(group);
        return actions;
    };

    auto *basis = page("Entscheidungsfindung");
    auto *basisActions = row(*basis);
    if (recorded) {
        actionButton(*basisActions, "Status ändern", [this, decision] { editStatus(decision); });
    } else {
        actionButton(*basisActions, "Entwurf bearbeiten", [this, decision] { editDraft(decision, false); });
    }
    showField(*basis, "Status", choiceText(statusChoices(true), decision["status"]));
    showFields(*basis, decision, basisFields);
    basis->addStretch();

    auto *alternativesPage = page("Alternativen");
    if (!recorded) {
        actionButton(*row(*alternativesPage), "Alternative hinzufügen", [this] { editChild("alternatives"); });
    }
    if (alternatives.isEmpty()) {
        alternativesPage->addWidget(textLabel("Keine Alternativen erfasst.", alternativesPage->parentWidget()));
    }
    for (const auto &value : alternatives) {
        const auto alternative = value.toObject();
        auto *entry = entryGroup(*alternativesPage, alternative["name"].toString());
        showFields(*entry, alternative, std::span{alternativeFields}.subspan(1));
        if (!recorded) {
            auto *actions = row(*entry);
            actionButton(*actions, "Bearbeiten", [this, alternative] { editChild("alternatives", alternative); });
            actionButton(*actions, "Entfernen", [this, alternative] {
                removeChild("alternatives", alternative["id"].toInt());
            });
        }
    }
    alternativesPage->addStretch();

    auto *resolution = page("Beschluss");
    if (recorded) {
        showField(*resolution, "Festgehalten am", timestamp(decision["recorded_at"]));
    } else {
        auto *actions = row(*resolution);
        actionButton(*actions, "Entwurf bearbeiten", [this, decision] { editDraft(decision, false); });
        actionButton(*actions, "Beschluss festhalten", [this, decision] { editDraft(decision, true); });
    }
    if (decision["selected_alternative_id"].isDouble()) {
        showField(*resolution, "Gewählte Alternative",
                  choiceText(alternativeChoices(alternatives), decision["selected_alternative_id"]));
    }
    showFields(*resolution, decision, resolutionFields);
    resolution->addStretch();

    auto *forecasts = page("Prognosen");
    actionButton(*row(*forecasts), "Prognose hinzufügen", [this] { editChild("forecasts"); });
    if (decision["forecasts"].toArray().isEmpty()) {
        forecasts->addWidget(textLabel("Keine Prognosen erfasst.", forecasts->parentWidget()));
    }
    for (const auto &value : decision["forecasts"].toArray()) {
        const auto forecast = value.toObject();
        QString caption = "Erfasst am " + timestamp(forecast["created_at"]);
        if (forecast["after_record"].toBool()) caption += " · nach dem Beschluss erfasst";
        auto *entry = entryGroup(*forecasts, caption);
        showFields(*entry, forecast, forecastFields);
        showFields(*entry, forecast, evaluationFields);
        auto *actions = row(*entry);
        const bool evaluated = forecast["evaluated_at"].isString();
        if (!recorded && !evaluated) {
            actionButton(*actions, "Erwartung bearbeiten", [this, forecast] { editChild("forecasts", forecast); });
            actionButton(*actions, "Entfernen", [this, forecast] { removeChild("forecasts", forecast["id"].toInt()); });
        }
        actionButton(*actions, evaluated ? "Bewertung bearbeiten" : "Eintreten bewerten",
                     [this, forecast] { editChild("forecasts", forecast, true); });
    }
    forecasts->addStretch();

    auto *timeline = page("Verlauf");
    actionButton(*row(*timeline), "Verlaufseintrag hinzufügen", [this] { editChild("timeline"); });
    if (decision["timeline"].toArray().isEmpty()) {
        timeline->addWidget(textLabel("Keine Verlaufseinträge vorhanden.", timeline->parentWidget()));
    }
    for (const auto &value : decision["timeline"].toArray()) {
        const auto item = value.toObject();
        const auto caption = QStringLiteral("%1 · %2").arg(timestamp(item["occurred_at"]),
                                                           choiceText(timelineChoices, item["kind"]));
        auto *entry = entryGroup(*timeline, caption);
        if (item["after_record"].toBool()) {
            entry->addWidget(textLabel("Nach dem Beschluss erfasst am " + timestamp(item["created_at"]),
                                       entry->parentWidget()));
        }
        entry->addWidget(markdownLabel(item["content"].toString(), entry->parentWidget()));
    }
    timeline->addStretch();

    auto *retrospectives = page("Retrospektiven");
    if (recorded) {
        actionButton(*row(*retrospectives), "Retrospektive hinzufügen", [this] { editChild("retrospectives"); });
        if (decision["retrospectives"].toArray().isEmpty()) {
            retrospectives->addWidget(textLabel("Keine Retrospektiven erfasst.", retrospectives->parentWidget()));
        }
    } else {
        retrospectives->addWidget(textLabel("Retrospektiven sind nach dem Festhalten des Beschlusses verfügbar.",
                                            retrospectives->parentWidget()));
    }
    for (const auto &value : decision["retrospectives"].toArray()) {
        const auto review = value.toObject();
        auto *entry = entryGroup(*retrospectives, timestamp(review["reviewed_at"]));
        showFields(*entry, review, std::span{retrospectiveFields}.subspan(1));
    }
    retrospectives->addStretch();

    tabs->setCurrentIndex(currentTab);
    tabs->show();
}

void DecisionJournalView::editDraft(const QJsonObject &decision, const bool record) {
    const auto path = decisionPath(currentId) + (record ? "/record" : "");
    const bool showResolution = record || currentTab == 2;
    openForm(record ? "Beschluss festhalten" : "Entwurf bearbeiten", path, record ? "POST" : "PUT",
        [decision, record, showResolution](DecisionJournalForm &form) {
            auto &basis = form.addPage("Entscheidungsfindung");
            form.addFields(basis, decision, titleFields);
            if (!record) {
                form.addChoice(basis, "status", "Status", statusChoices(false), decision["status"]);
            } else {
                form.explain("Mit dem Festhalten wird der Status auf Entschieden gesetzt. Die Entscheidungsgrundlage, "
                             "die Alternativen, der Beschluss und die bisherigen Erwartungen werden schreibgeschützt.");
                form.buttons->button(QDialogButtonBox::Save)->setText("Beschluss festhalten");
            }
            form.addFields(basis, decision, basisFields);
            auto &resolution = form.addPage("Beschluss");
            form.addChoice(resolution, "selected_alternative_id", "Gewählte Alternative",
                           alternativeChoices(decision["alternatives"].toArray()), decision["selected_alternative_id"]);
            form.addFields(resolution, decision, resolutionFields);
            if (showResolution) form.tabs->setCurrentIndex(1);
        }, {"title"}, true);
}

void DecisionJournalView::editStatus(const QJsonObject &decision) {
    openForm("Status ändern", decisionPath(currentId) + "/status", "PUT", [decision](DecisionJournalForm &form) {
        form.addChoice(form.addPage("Status"), "status", "Status", statusChoices(true), decision["status"]);
        form.resize(520, 200);
    }, {}, true);
}

void DecisionJournalView::editChild(const QString &section, const QJsonObject &entry, const bool evaluate) {
    const int id = entry["id"].toInt();
    const auto path = childPath(currentId, section, id);
    if (section == "alternatives") {
        openForm(id ? "Alternative bearbeiten" : "Alternative hinzufügen", path, id ? "PUT" : "POST",
            [entry](DecisionJournalForm &form) {
                form.addFields(form.addPage("Alternative"), entry, alternativeFields);
            }, {"name"});
    } else if (section == "forecasts" && evaluate) {
        openForm("Eintreten bewerten", path + "/evaluation", "PUT", [entry](DecisionJournalForm &form) {
            if (!entry["evaluated_at"].isString()) {
                form.explain("Mit der ersten Bewertung wird die ursprüngliche Erwartung festgehalten.");
            }
            form.addFields(form.addPage("Bewertung"), entry, evaluationFields);
        }, {"actual_development", "assessment"});
    } else if (section == "forecasts") {
        openForm(id ? "Erwartung bearbeiten" : "Prognose hinzufügen", path, id ? "PUT" : "POST",
            [entry](DecisionJournalForm &form) {
                form.addFields(form.addPage("Prognose"), entry, forecastFields);
            }, {"expected_development"});
    } else if (section == "timeline") {
        openForm("Verlaufseintrag hinzufügen", path, "POST", [](DecisionJournalForm &form) {
            auto &page = form.addPage("Verlaufseintrag");
            form.addChoice(page, "kind", "Eintragsart", timelineChoices, "note");
            form.addFields(page, {}, timelineFields);
        }, {"content"});
    } else if (section == "retrospectives") {
        openForm("Retrospektive hinzufügen", path, "POST", [](DecisionJournalForm &form) {
            form.addFields(form.addPage("Retrospektive"), {}, retrospectiveFields);
        });
    }
}

void DecisionJournalView::removeChild(const QString &section, const int id) {
    const auto prompt = section == "alternatives" ? "Diese Alternative entfernen?" : "Diese Prognose entfernen?";
    if (QMessageBox::question(this, "Eintrag entfernen", prompt) != QMessageBox::Yes) return;

    const int decisionId = currentId;
    tabs->setEnabled(false);
    apiClient.requestDecisionJournal(childPath(decisionId, section, id), "DELETE", {}, *this,
        [this, decisionId](const bool ok, const int status, const QJsonDocument &) {
            tabs->setEnabled(true);
            if (!ok) {
                QMessageBox::warning(this, "Eintrag entfernen", saveError(status));
                return;
            }
            if (currentId == decisionId) loadDecision(decisionId);
        });
}

void DecisionJournalView::openForm(const QString &title, const QString &path, const QByteArray &method,
                                   const std::function<void(DecisionJournalForm &)> &setup,
                                   const QStringList &required, const bool refreshOverview) {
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
        form.tabs->setEnabled(false);
        apiClient.requestDecisionJournal(path, method, values, form,
            [this, &form, path, decisionId, refreshOverview](const bool ok, const int status, const QJsonDocument &response) {
                const int id = path.isEmpty() ? response.object()["id"].toInt() : decisionId;
                if (!ok || !id) {
                    form.setMessage(saveError(status));
                    form.buttons->setEnabled(true);
                    form.tabs->setEnabled(true);
                    return;
                }
                form.accept();
                if (refreshOverview) loadList(id);
                else if (currentId == id) loadDecision(id);
            });
    });
    execDialog(form);
}
