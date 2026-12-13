#include "ExperimentView.h"

#include "CommentUi.h"
#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "UiLocale.h"
#include "resources/Icons.h"
#include "../api/ApiClient.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextDocument>
#include <QTimer>
#include <QTimeZone>
#include <QVBoxLayout>

#include <algorithm>

namespace {
constexpr std::pair<const char *, const char *> statuses[] = {
    {"active", "Aktiv"},
    {"evaluating", "Auswertung"},
    {"planned", "Geplant"},
    {"completed", "Abgeschlossen"},
    {"cancelled", "Abgebrochen"},
};

struct Field {
    const char *key;
    const char *label;
    const char *prompt;
};

constexpr Field hypothesisField{"hypothesis", "Hypothese", "Welche Veränderung erwarte ich?"};
constexpr Field situationField{"initial_situation", "Ausgangssituation", "Wie sieht der gegenwärtige Zustand aus?"};
constexpr Field rulesField{"rules", "Versuchsregeln", "Welche temporären Regeln oder Veränderungen gelten?"};
constexpr Field resultField{"result", "Ergebnis", "Was hat sich tatsächlich verändert?"};
constexpr Field evaluationFields[] = {
    {"deviations", "Abweichungen", "Welche Regelverstöße, Störfaktoren oder unerwarteten Einflüsse gab es?"},
    {"insights", "Erkenntnisse", "Was habe ich daraus gelernt?"},
    {"consequences", "Konsequenzen", "Was möchte ich zukünftig daraus ableiten?"},
};
constexpr std::pair<const char *, const char *> assessments[] = {
    {"confirmed", "Bestätigt"},
    {"partially_confirmed", "Teilweise bestätigt"},
    {"disproved", "Widerlegt"},
    {"inconclusive", "Nicht beurteilbar"},
};

QString pathFor(const int id) { return QStringLiteral("/%1").arg(id); }

const QTimeZone &experimentTimeZone() {
    static const QTimeZone zone("Europe/Berlin");
    return zone;
}

QDate plannedDate(const QJsonObject &experiment, const char *key) {
    return QDate::fromString(experiment[key].toString(), Qt::ISODate);
}

QDateTime actualTime(const QJsonObject &experiment, const char *key) {
    return QDateTime::fromString(experiment[key].toString(), Qt::ISODateWithMs).toTimeZone(experimentTimeZone());
}

QString dateText(const QDate &date) { return germanUiLocale().toString(date, "dd.MM.yyyy"); }

QString assessmentText(const QJsonObject &experiment) {
    const auto value = experiment["hypothesis_assessment"].toString();
    for (const auto &[key, label] : assessments) {
        if (value == key) return label;
    }
    return {};
}

struct Progress {
    qint64 elapsed;
    qint64 remaining;
    int percent;
};

Progress experimentProgress(const QDateTime &start, const QDateTime &cutoff) {
    const auto now = QDateTime::currentDateTimeUtc();
    const auto elapsed = std::max<qint64>(0, start.secsTo(now));
    const auto remaining = std::max<qint64>(0, now.secsTo(cutoff));
    const auto total = start.secsTo(cutoff);
    const int percent = total > 0 ? static_cast<int>(100 * std::min(elapsed, total) / total) : 100;
    return Progress{elapsed, remaining, percent};
}

QString durationText(const qint64 seconds) {
    const auto minutes = seconds / 60;
    const auto days = minutes / (24 * 60);
    const auto hours = minutes / 60 % 24;
    if (days) return QStringLiteral("%1 T %2 Std.").arg(days).arg(hours);
    if (hours) return QStringLiteral("%1 Std. %2 Min.").arg(hours).arg(minutes % 60);
    if (seconds && !minutes) return QStringLiteral("< 1 Min.");
    return QStringLiteral("%1 Min.").arg(minutes);
}

QLabel *plainLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setContextMenuPolicy(Qt::NoContextMenu);
    return label;
}

void addHeading(QVBoxLayout &layout, const QString &title) {
    auto *label = plainLabel(title, layout.parentWidget());
    label->setStyleSheet(Theme::style("font-weight: ${fontWeightEmphasis};"));
    layout.addWidget(label);
}

void addMarkdown(QVBoxLayout &layout, const QString &text) {
    auto *label = plainLabel({}, layout.parentWidget());
    label->setTextFormat(Qt::RichText);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    QTextDocument document;
    QTextDocument::MarkdownFeatures features = QTextDocument::MarkdownDialectGitHub;
    features |= QTextDocument::MarkdownNoHTML;
    document.setMarkdown(text, features);
    label->setText(document.toHtml());
    layout.addWidget(label);
}

void addSection(QVBoxLayout &layout, const QJsonObject &experiment, const Field &field) {
    const auto text = experiment[field.key].toString();
    if (text.trimmed().isEmpty()) return;
    addHeading(layout, field.label);
    addMarkdown(layout, text);
}

QString timingSummary(const QJsonObject &experiment) {
    const auto plannedStart = plannedDate(experiment, "planned_start_date");
    const auto plannedEnd = plannedDate(experiment, "planned_end_date");
    const auto range = plannedStart == plannedEnd ? dateText(plannedStart)
                                                   : dateText(plannedStart) + " – " + dateText(plannedEnd);
    QStringList lines{"Geplanter Zeitraum · " + range};
    const auto appendTime = [&](const char *key, const QString &label) {
        const auto time = actualTime(experiment, key);
        if (time.isValid()) lines.append(label + " " + germanUiLocale().toString(time, "dd.MM.yyyy, HH:mm"));
    };
    appendTime("started_at", "Gestartet am");
    appendTime("ended_at", "Beendet am");
    appendTime("evaluated_at", "Ausgewertet am");
    return lines.join('\n');
}

QJsonValue optionalText(const QString &text) {
    return text.trimmed().isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(text);
}

class ExperimentForm final : public QDialog {
public:
    ExperimentForm(const QString &title, const QJsonObject &data, const bool evaluation, QWidget *parent)
        : QDialog(parent) {
        setWindowTitle(title);
        auto *layout = new QVBoxLayout(this);
        scroll = new QScrollArea(this);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        auto *content = new QWidget(scroll);
        scroll->setWidget(content);
        fields = new QFormLayout(content);
        fields->setRowWrapPolicy(QFormLayout::WrapAllRows);
        fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        layout->addWidget(scroll, 1);
        message = plainLabel({}, this);
        message->setStyleSheet(Theme::style("color: ${textSecondary};"));
        message->hide();
        layout->addWidget(message);
        buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, this, &ExperimentForm::reject);

        if (evaluation) {
            addText(data, resultField);
            assessment = new QComboBox(content);
            assessment->addItem("Keine Angabe");
            for (const auto &[key, label] : assessments) assessment->addItem(label, QString(key));
            const auto saved = assessment->findData(data["hypothesis_assessment"].toString());
            if (saved > 0) assessment->setCurrentIndex(saved);
            fields->addRow("Hypothesenbewertung", assessment);
            for (const auto &field : evaluationFields) addText(data, field);
        } else {
            titleEdit = new QLineEdit(data["title"].toString(), content);
            fields->addRow("Titel", titleEdit);
            start = addDate("Geplanter Beginn", plannedDate(data, "planned_start_date"));
            end = addDate("Geplantes Ende", plannedDate(data, "planned_end_date"));
            for (const auto &field : {hypothesisField, situationField, rulesField}) addText(data, field);
        }
        resize(620, 620);
    }

    QJsonObject values() const {
        QJsonObject result;
        for (const auto &[key, editor] : editors) result[key] = optionalText(editor->toPlainText());
        if (titleEdit) {
            result["title"] = titleEdit->text().trimmed();
            result["planned_start_date"] = start->dateTime().date().toString(Qt::ISODate);
            result["planned_end_date"] = end->dateTime().date().toString(Qt::ISODate);
        } else {
            result["hypothesis_assessment"] = optionalText(assessment->currentData().toString());
        }
        return result;
    }

    QString validationError() const {
        if (!titleEdit) return {};
        if (titleEdit->text().trimmed().isEmpty()) return "Bitte gib einen Titel ein.";
        if (!start->dateTime().isValid() || !end->dateTime().isValid()) {
            return "Bitte gib den geplanten Beginn und das geplante Ende an.";
        }
        if (start->dateTime().date() > end->dateTime().date()) {
            return "Das geplante Ende muss am oder nach dem geplanten Beginn liegen.";
        }
        return {};
    }

    void showMessage(const QString &text) {
        message->setText(text);
        message->setVisible(!text.isEmpty());
    }

    void setSaving(const bool saving) {
        buttons->setEnabled(!saving);
        scroll->setEnabled(!saving);
    }

    void reject() override {
        if (buttons->isEnabled()) QDialog::reject();
    }

    QDialogButtonBox *buttons;

private:
    void addText(const QJsonObject &data, const Field &field) {
        auto *editor = new QPlainTextEdit(data[field.key].toString(), fields->parentWidget());
        editor->setPlaceholderText(field.prompt);
        editor->setFixedHeight(86);
        auto *label = plainLabel(field.label, fields->parentWidget());
        label->setBuddy(editor);
        fields->addRow(label, editor);
        editors.append({QString(field.key), editor});
    }

    DateTimeButton *addDate(const QString &label, const QDate &saved) {
        auto *editor = new DateTimeButton(label, QDateTime(saved, QTime(12, 0), experimentTimeZone()),
                                          fields->parentWidget(), DateTimeButton::Mode::Date);
        fields->addRow(label, editor);
        return editor;
    }

    QScrollArea *scroll;
    QFormLayout *fields;
    QLabel *message;
    QLineEdit *titleEdit = nullptr;
    QComboBox *assessment = nullptr;
    QList<std::pair<QString, QPlainTextEdit *>> editors;
    DateTimeButton *start = nullptr;
    DateTimeButton *end = nullptr;
};
}

ExperimentView::ExperimentView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    listMessage = plainLabel({}, this);
    listMessage->setMargin(Theme::metric("spaceXl"));
    listMessage->hide();
    layout->addWidget(listMessage);
    scroll = new QScrollArea(this);
    scroll->setAccessibleName("Experimente");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(scroll, 1);

    timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (isVisible() && nextEnd.isValid() && QDateTime::currentDateTimeUtc() >= nextEnd) refresh();
    });
    timer->start(60'000);
}

void ExperimentView::refresh() {
    const auto request = ++listRequest;
    apiClient.requestExperiment({}, "GET", {}, *this, [this, request](bool ok, int, const QJsonDocument &response) {
        if (request != listRequest) return;
        if (!ok || !response.isArray()) {
            showMessage("Die Experimente konnten nicht geladen werden.");
            return;
        }
        const auto experiments = response.array();
        showMessage(experiments.isEmpty() ? "Noch keine Experimente vorhanden." : QString{});
        if (experiments == currentExperiments) return;
        currentExperiments = experiments;
        showCards(experiments);
    });
}

void ExperimentView::showMessage(const QString &message) {
    listMessage->setText(message);
    listMessage->setVisible(!message.isEmpty());
}

void ExperimentView::showCards(const QJsonArray &experiments) {
    const int position = scroll->verticalScrollBar()->value();
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    const int margin = Theme::metric("spaceLg");
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->setSpacing(Theme::metric("spaceMd"));
    layout->setAlignment(Qt::AlignTop);
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    nextEnd = {};
    for (const auto &value : experiments) layout->addWidget(createCard(value.toObject(), content));
    scroll->setWidget(content);
    scroll->verticalScrollBar()->setValue(position);
}

QWidget *ExperimentView::createCard(const QJsonObject &experiment, QWidget *parent) {
    const auto title = experiment["title"].toString();
    const auto status = experiment["status"].toString();
    auto *card = new QFrame(parent);
    card->setObjectName("experimentCard");
    card->setAccessibleName(title);
    card->setFocusPolicy(Qt::StrongFocus);
    card->setContextMenuPolicy(Qt::CustomContextMenu);
    card->setStyleSheet(Theme::style(R"(
        QFrame#experimentCard {
            background: ${surfaceRaised};
            border: ${borderWidth}px solid ${borderSubtle};
            border-radius: ${radiusMd}px;
        }
        QFrame#experimentCard:focus { border-color: ${borderFocus}; }
    )"));
    connect(card, &QWidget::customContextMenuRequested, this, [this, card, experiment](const QPoint &position) {
        showCardMenu(experiment, card->mapToGlobal(position));
    });

    auto *layout = new QVBoxLayout(card);
    const int padding = Theme::metric("spaceMd");
    layout->setContentsMargins(padding, padding, padding, padding);
    layout->setSpacing(Theme::metric("spaceSm"));
    auto *header = new QHBoxLayout;
    auto *heading = plainLabel(title, card);
    heading->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    heading->setStyleSheet(Theme::style("font-size: ${fontTitle}px; font-weight: ${fontWeightEmphasis};"));
    header->addWidget(heading, 1);
    for (const auto &[key, label] : statuses) {
        if (status != key) continue;
        auto *statusLabel = plainLabel(label, card);
        statusLabel->setWordWrap(false);
        statusLabel->setStyleSheet(Theme::style("color: ${textSecondary};"));
        header->addWidget(statusLabel, 0, Qt::AlignTop);
        break;
    }
    layout->addLayout(header);

    auto *timing = plainLabel(timingSummary(experiment), card);
    timing->setStyleSheet(Theme::style("color: ${textSecondary};"));
    layout->addWidget(timing);
    const bool active = status == "active";
    if (active) {
        const auto start = actualTime(experiment, "started_at");
        const auto cutoff = plannedDate(experiment, "planned_end_date").addDays(1).startOfDay(experimentTimeZone());
        if (!nextEnd.isValid() || cutoff < nextEnd) nextEnd = cutoff;
        auto *bar = new QProgressBar(card);
        bar->setAccessibleName("Zeitlicher Fortschritt");
        bar->setContextMenuPolicy(Qt::NoContextMenu);
        bar->setTextVisible(false);
        bar->setFixedHeight(Theme::metric("learningProgressHeight"));
        bar->setStyleSheet(Theme::style(Theme::learningProgress));
        layout->addWidget(bar);
        auto *duration = plainLabel({}, card);
        duration->setStyleSheet(Theme::style("color: ${textSecondary};"));
        layout->addWidget(duration);
        const auto update = [bar, duration, start, cutoff] {
            const auto progress = experimentProgress(start, cutoff);
            bar->setValue(progress.percent);
            duration->setText("Bisher " + durationText(progress.elapsed) + " · Verbleibend " + durationText(progress.remaining));
        };
        connect(timer, &QTimer::timeout, bar, update);
        update();
        addSection(*layout, experiment, rulesField);
    }
    addSection(*layout, experiment, hypothesisField);
    addSection(*layout, experiment, situationField);
    if (!active) addSection(*layout, experiment, rulesField);
    addSection(*layout, experiment, resultField);
    const auto assessment = assessmentText(experiment);
    if (!assessment.isEmpty()) layout->addWidget(plainLabel("Hypothesenbewertung · " + assessment, card));
    for (const auto &field : evaluationFields) addSection(*layout, experiment, field);
    return card;
}

void ExperimentView::showCardMenu(const QJsonObject &experiment, const QPoint &position) {
    const int id = experiment["entity_id"].toInt();
    const auto status = experiment["status"].toString();
    const auto title = experiment["title"].toString();
    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Edit), "Planung bearbeiten", this, [this, experiment] {
        openForm(Form::Plan, experiment);
    });
    if (status == "completed") {
        menu.addAction(Icons::get(Icons::Edit), "Auswertung bearbeiten", this, [this, experiment] {
            openForm(Form::Evaluation, experiment);
        });
    }
    menu.addAction(Icons::get(Icons::Comments), "Kommentare", this, [this, id, title] { openComments(id, title); });

    menu.addSeparator();
    if (status == "planned") {
        menu.addAction(Icons::get(Icons::Play), "Experiment starten", this, [this, id] { runAction(id, "start"); });
    } else if (status == "active") {
        menu.addAction(Icons::get(Icons::Check), "Experiment beenden", this, [this, id] { runAction(id, "end"); });
    } else if (status == "evaluating") {
        menu.addAction(Icons::get(Icons::Check), "Auswertung abschließen", this, [this, experiment] {
            openForm(Form::Complete, experiment);
        });
    }
    if (status == "planned" || status == "active") {
        menu.addAction("Experiment abbrechen", this, [this, id] { runAction(id, "cancel"); });
    }
    menu.addAction(Icons::get(Icons::Delete), "Experiment löschen", this, [this, id] { deleteExperiment(id); });
    menu.exec(position);
}

void ExperimentView::createExperiment() { openForm(Form::Create); }

void ExperimentView::openForm(const Form mode, const QJsonObject &experiment) {
    const bool creating = mode == Form::Create;
    const bool evaluation = mode == Form::Complete || mode == Form::Evaluation;
    const QByteArray method = creating || mode == Form::Complete ? "POST" : "PUT";
    const auto path = creating ? QString{} : pathFor(experiment["entity_id"].toInt()) + (evaluation ? "/evaluation" : "");
    QString title;
    switch (mode) {
        case Form::Create: title = "Neues Experiment"; break;
        case Form::Plan: title = "Planung bearbeiten"; break;
        case Form::Complete: title = "Auswertung abschließen"; break;
        case Form::Evaluation: title = "Auswertung bearbeiten"; break;
    }
    ExperimentForm form(title, experiment, evaluation, this);
    if (creating) form.buttons->button(QDialogButtonBox::Save)->setText("Erstellen");
    if (mode == Form::Complete) form.buttons->button(QDialogButtonBox::Save)->setText("Abschließen");
    prepareFormDialog(form, *form.buttons, 520);
    connect(form.buttons, &QDialogButtonBox::accepted, &form, [&, this] {
        const auto error = form.validationError();
        form.showMessage(error);
        if (!error.isEmpty()) return;
        form.setSaving(true);
        apiClient.requestExperiment(path, method, form.values(), form,
            [this, &form, creating](bool ok, int status, const QJsonDocument &) {
                if (!ok) {
                    form.setSaving(false);
                    form.showMessage(status == 409 ? "Der Status hat sich geändert. Öffne das Experiment erneut."
                                                   : "Die Änderung konnte nicht gespeichert werden.");
                    return;
                }
                form.accept();
                if (creating) scroll->verticalScrollBar()->setValue(0);
                refresh();
            });
    });
    execDialog(form);
}

void ExperimentView::runAction(const int id, const QString &action) {
    if (action == "cancel" && QMessageBox::question(this, "Experiment abbrechen",
            "Möchtest du dieses Experiment abbrechen?", QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
            != QMessageBox::Yes) return;
    changeExperiment(pathFor(id) + '/' + action, "POST");
}

void ExperimentView::deleteExperiment(const int id) {
    if (QMessageBox::question(this, "Experiment löschen", "Möchtest du das Experiment samt Kommentaren löschen?",
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    changeExperiment(pathFor(id), "DELETE");
}

void ExperimentView::changeExperiment(const QString &path, const QByteArray &method) {
    apiClient.requestExperiment(path, method, {}, *this, [this](bool ok, int status, const QJsonDocument &) {
        if (!ok) {
            const QString message = status == 409 ? "Der Status des Experiments hat sich geändert."
                                                  : "Die Aktion konnte nicht ausgeführt werden.";
            QMessageBox::warning(this, "Experimente", message);
            if (status != 409 && status != 404) return;
        }
        refresh();
    });
}

void ExperimentView::openComments(const int id, const QString &title) {
    apiClient.getEntityComments(id, *this, [this, id, title](std::vector<Comment> comments) {
        showCommentsDialog(this, apiClient, id, "Kommentare – " + title, comments);
    });
}
