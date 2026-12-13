#include "ExperimentView.h"

#include "CommentUi.h"
#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "UiLocale.h"
#include "resources/Icons.h"
#include "../api/ApiClient.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QTextDocument>
#include <QTimer>
#include <QTimeZone>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>

namespace {
constexpr int SummaryRole = Qt::UserRole + 1;

struct Status {
    const char *key;
    const char *label;
    const char *group;
};

constexpr Status statuses[] = {
    {"active", "Aktiv", "Aktive Experimente"},
    {"evaluating", "Auswertung", "Ausstehende Auswertungen"},
    {"planned", "Geplant", "Geplante Experimente"},
    {"completed", "Abgeschlossen", "Abgeschlossene Experimente"},
    {"cancelled", "Abgebrochen", "Abgebrochene Experimente"},
};

struct Field {
    const char *key;
    const char *label;
    const char *prompt;
};

constexpr Field motivationFields[] = {
    {"motivation", "Motivation", "Warum möchte ich dieses Experiment durchführen?"},
    {"hypothesis", "Hypothese", "Welche Veränderung erwarte ich?"},
};
constexpr Field situationField{"initial_situation", "Ausgangssituation", "Wie sieht der gegenwärtige Zustand aus?"};
constexpr Field rulesField{"rules", "Versuchsregeln", "Welche temporären Regeln oder Veränderungen gelten?"};
constexpr Field observationField{"observation_criteria", "Beobachtungskriterien", "Worauf möchte ich achten?"};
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

QString dateRange(const QDate &start, const QDate &end) {
    if (start.isValid() && end.isValid()) {
        return start == end ? dateText(start) : dateText(start) + " – " + dateText(end);
    }
    if (start.isValid()) return "ab " + dateText(start);
    if (end.isValid()) return "bis " + dateText(end);
    return {};
}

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

std::optional<Progress> experimentProgress(const QJsonObject &experiment, const QDateTime &now) {
    if (experiment["status"].toString() != "active") return std::nullopt;
    const auto start = actualTime(experiment, "started_at");
    const auto cutoff = plannedDate(experiment, "planned_end_date").addDays(1).startOfDay(experimentTimeZone());
    if (!start.isValid() || !cutoff.isValid()) return std::nullopt;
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

QString listSummary(const Status &status, const QJsonObject &experiment, const std::optional<Progress> &progress) {
    QStringList parts{status.label};
    const auto start = actualTime(experiment, "started_at");
    const auto end = actualTime(experiment, "ended_at");
    const auto plannedStart = plannedDate(experiment, "planned_start_date");
    const auto plannedEnd = plannedDate(experiment, "planned_end_date");
    const auto range = start.isValid() ? dateRange(start.date(), end.date()) : dateRange(plannedStart, plannedEnd);
    if (!range.isEmpty()) {
        parts.append(!start.isValid() && experiment["status"].toString() == "cancelled" ? "geplant " + range : range);
    }
    if (progress) {
        parts.append("geplant bis " + dateText(plannedEnd));
        parts.append(QStringLiteral("%1 %").arg(progress->percent));
    }
    const auto assessment = assessmentText(experiment);
    if (!assessment.isEmpty()) parts.append(assessment);
    return parts.join(" · ");
}

QLabel *plainLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

void addHeading(QVBoxLayout &layout, const QString &title) {
    auto *label = plainLabel(title, layout.parentWidget());
    label->setStyleSheet(Theme::style("font-size: ${fontTitle}px; font-weight: ${fontWeightEmphasis};"));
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
    QStringList lines;
    const auto appendTime = [&](const char *key, const QString &label) {
        const auto time = actualTime(experiment, key);
        if (time.isValid()) lines.append(label + " " + germanUiLocale().toString(time, "dd.MM.yyyy, HH:mm"));
    };
    appendTime("started_at", "Gestartet am");
    appendTime("ended_at", "Beendet am");
    appendTime("evaluated_at", "Ausgewertet am");
    const auto planned = dateRange(plannedDate(experiment, "planned_start_date"),
                                   plannedDate(experiment, "planned_end_date"));
    if (!planned.isEmpty()) lines.append("Geplanter Zeitraum · " + planned);
    return lines.join('\n');
}

class ExperimentListDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override {
        return {0, index.data(Qt::UserRole).isValid() ? 48 : 34};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        const bool entry = index.data(Qt::UserRole).isValid();
        if (entry) paintListItemState(*painter, option.rect, option);
        const int inset = Theme::metric("spaceXl");
        auto line = option.rect.adjusted(inset, 4, -inset, -4);
        if (entry) line.setHeight(line.height() / 2);
        auto font = option.font;
        font.setPixelSize(Theme::metric(entry ? "fontBody" : "fontTitle"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(option.palette.text().color());
        painter->drawText(line, Qt::AlignVCenter, QFontMetrics(font).elidedText(
            index.data().toString(), Qt::ElideRight, line.width()));
        if (entry) {
            line.translate(0, line.height());
            font.setPixelSize(Theme::metric("fontCaption"));
            font.setWeight(QFont::Normal);
            painter->setFont(font);
            painter->setPen(Theme::color("textSecondary"));
            painter->drawText(line, Qt::AlignVCenter, QFontMetrics(font).elidedText(
                index.data(SummaryRole).toString(), Qt::ElideRight, line.width()));
        }
        painter->restore();
    }
};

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
            for (const auto &field : motivationFields) addText(data, field);
            for (const auto &field : {situationField, rulesField, observationField}) addText(data, field);
            start = addDate("Geplanter Beginn", plannedDate(data, "planned_start_date"));
            end = addDate("Geplantes Ende", plannedDate(data, "planned_end_date"));
        }
        resize(620, 620);
    }

    QJsonObject values() const {
        QJsonObject result;
        for (const auto &[key, editor] : editors) result[key] = optionalText(editor->toPlainText());
        if (titleEdit) {
            result["title"] = titleEdit->text().trimmed();
            result["planned_start_date"] = optionalText(start.date().toString(Qt::ISODate));
            result["planned_end_date"] = optionalText(end.date().toString(Qt::ISODate));
        } else {
            result["hypothesis_assessment"] = optionalText(assessment->currentData().toString());
        }
        return result;
    }

    QString validationError() const {
        if (!titleEdit) return {};
        if (titleEdit->text().trimmed().isEmpty()) return "Bitte gib einen Titel ein.";
        if (start.date().isValid() && end.date().isValid() && start.date() > end.date()) {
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
    struct OptionalDate {
        QCheckBox *enabled = nullptr;
        DateTimeButton *editor = nullptr;

        QDate date() const { return enabled->isChecked() ? editor->dateTime().date() : QDate{}; }
    };

    void addText(const QJsonObject &data, const Field &field) {
        auto *editor = new QPlainTextEdit(data[field.key].toString(), fields->parentWidget());
        editor->setPlaceholderText(field.prompt);
        editor->setFixedHeight(86);
        auto *label = plainLabel(field.label, fields->parentWidget());
        label->setBuddy(editor);
        fields->addRow(label, editor);
        editors.append({QString(field.key), editor});
    }

    OptionalDate addDate(const QString &label, const QDate &saved) {
        auto *row = new QWidget(fields->parentWidget());
        auto *layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        auto *enabled = new QCheckBox("Angeben", row);
        enabled->setChecked(saved.isValid());
        const auto initial = saved.isValid() ? QDateTime(saved, QTime(12, 0))
                                             : QDateTime::currentDateTime().toTimeZone(experimentTimeZone());
        auto *editor = new DateTimeButton(label, initial, row, DateTimeButton::Mode::Date);
        editor->setEnabled(enabled->isChecked());
        connect(enabled, &QCheckBox::toggled, editor, &QWidget::setEnabled);
        layout->addWidget(enabled);
        layout->addWidget(editor, 1);
        fields->addRow(label, row);
        return {enabled, editor};
    }

    QScrollArea *scroll;
    QFormLayout *fields;
    QLabel *message;
    QLineEdit *titleEdit = nullptr;
    QComboBox *assessment = nullptr;
    QList<std::pair<QString, QPlainTextEdit *>> editors;
    OptionalDate start;
    OptionalDate end;
};
}

ExperimentView::ExperimentView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    pages = new QStackedWidget(this);
    layout->addWidget(pages);

    const int margin = Theme::metric("spaceXl");
    const int padding = Theme::metric("spaceMd");
    overview = new QWidget(pages);
    auto *overviewLayout = new QVBoxLayout(overview);
    overviewLayout->setContentsMargins(0, 0, 0, 0);
    overviewLayout->setSpacing(0);
    auto *overviewHeader = new QHBoxLayout;
    overviewHeader->setContentsMargins(margin, padding, margin, padding);
    overviewHeader->addStretch(1);
    auto *create = new QPushButton(Icons::get(Icons::Add), "Neues Experiment", overview);
    overviewHeader->addWidget(create);
    overviewLayout->addLayout(overviewHeader);
    connect(create, &QPushButton::clicked, this, &ExperimentView::createExperiment);
    listMessage = plainLabel({}, overview);
    listMessage->setMargin(margin);
    listMessage->hide();
    overviewLayout->addWidget(listMessage);
    list = new QListWidget(overview);
    list->setAccessibleName("Experimente");
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    list->setMouseTracking(true);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setItemDelegate(new ExperimentListDelegate(list));
    overviewLayout->addWidget(list, 1);
    pages->addWidget(overview);

    detail = new QWidget(pages);
    auto *detailLayout = new QVBoxLayout(detail);
    detailLayout->setContentsMargins(0, 0, 0, 0);
    detailLayout->setSpacing(0);
    auto *header = new QHBoxLayout;
    header->setContentsMargins(margin, padding, margin, padding);
    auto *back = new QToolButton(detail);
    back->setIcon(Icons::get(Icons::ChevronLeft));
    back->setIconSize(Theme::iconSize("iconStandard"));
    back->setStyleSheet(Theme::style(Theme::flatToolButton));
    back->setAccessibleName("Zurück zur Liste");
    back->setToolTip("Zurück zur Liste");
    header->addWidget(back);
    connect(back, &QToolButton::clicked, this, &ExperimentView::showOverview);
    heading = plainLabel({}, detail);
    heading->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    heading->setStyleSheet(Theme::style("font-size: ${fontHeading}px; font-weight: ${fontWeightEmphasis};"));
    header->addWidget(heading, 1);
    statusLabel = plainLabel({}, detail);
    statusLabel->setWordWrap(false);
    statusLabel->setStyleSheet(Theme::style("color: ${textSecondary};"));
    header->addWidget(statusLabel);
    actionsButton = new QToolButton(detail);
    actionsButton->setIcon(Icons::get(Icons::Options));
    actionsButton->setIconSize(Theme::iconSize("iconAction"));
    actionsButton->setAccessibleName("Aktionen");
    actionsButton->setToolTip("Aktionen");
    actionsButton->setAutoRaise(true);
    actionsButton->setStyleSheet(Theme::style(Theme::toolButtonWithoutMenuIndicator));
    actionsButton->setPopupMode(QToolButton::InstantPopup);
    actionsMenu = new QMenu(actionsButton);
    actionsButton->setMenu(actionsMenu);
    header->addWidget(actionsButton);
    detailLayout->addLayout(header);

    detailMessage = plainLabel({}, detail);
    detailMessage->setMargin(margin);
    detailLayout->addWidget(detailMessage);
    detailScroll = new QScrollArea(detail);
    detailScroll->setFrameShape(QFrame::NoFrame);
    detailScroll->setWidgetResizable(true);
    detailScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detailLayout->addWidget(detailScroll, 1);
    pages->addWidget(detail);

    const auto openItem = [this](const QListWidgetItem *item) {
        const int id = item->data(Qt::UserRole).toInt();
        if (id && id != currentId) loadDetail(id);
    };
    connect(list, &QListWidget::itemClicked, this, openItem);
    connect(list, &QListWidget::itemActivated, this, openItem);
    connect(list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        const auto *item = list->itemAt(position);
        const int id = item ? item->data(Qt::UserRole).toInt() : 0;
        if (!id) return;
        const auto title = item->text();
        QMenu menu(this);
        const auto *comments = menu.addAction(Icons::get(Icons::Comments), "Kommentare");
        if (menu.exec(list->viewport()->mapToGlobal(position)) == comments) openComments(id, title);
    });

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (!isVisible()) return;
        if (!currentId && listHasProgress) loadList();
        if (progressBar && currentId) {
            const auto progress = experimentProgress(currentExperiment, QDateTime::currentDateTimeUtc());
            if (progress && progress->remaining == 0) loadDetail(currentId);
            else updateProgress();
        }
    });
    timer->start(60'000);
}

void ExperimentView::showOverview() {
    ++detailRequest;
    currentId = 0;
    currentExperiment = {};
    pages->setCurrentWidget(overview);
    loadList();
}

void ExperimentView::createExperiment() { openForm(Form::Create); }

void ExperimentView::loadList() {
    const auto request = ++listRequest;
    apiClient.requestExperiment({}, "GET", {}, *this, [this, request](bool ok, int, const QJsonDocument &response) {
        if (request != listRequest) return;
        if (!ok || !response.isArray()) {
            listMessage->setText("Die Experimente konnten nicht geladen werden.");
            listMessage->show();
            return;
        }

        const auto experiments = response.array();
        listMessage->setText("Noch keine Experimente vorhanden.");
        listMessage->setVisible(experiments.isEmpty());
        const auto *selected = list->currentItem();
        const int selectedId = selected ? selected->data(Qt::UserRole).toInt() : 0;
        const int scroll = list->verticalScrollBar()->value();
        list->clear();
        listHasProgress = false;
        const auto now = QDateTime::currentDateTimeUtc();
        for (const auto &status : statuses) {
            bool groupAdded = false;
            for (const auto &value : experiments) {
                const auto experiment = value.toObject();
                if (experiment["status"].toString() != status.key) continue;
                if (!groupAdded) {
                    auto *group = new QListWidgetItem(status.group, list);
                    group->setFlags(Qt::ItemIsEnabled);
                    groupAdded = true;
                }
                const auto title = experiment["title"].toString();
                const int id = experiment["entity_id"].toInt();
                const auto progress = experimentProgress(experiment, now);
                const auto summary = listSummary(status, experiment, progress);
                listHasProgress |= progress.has_value();
                auto *item = new QListWidgetItem(title, list);
                item->setData(Qt::UserRole, id);
                item->setData(SummaryRole, summary);
                item->setData(Qt::AccessibleTextRole, title + "\n" + summary);
                item->setToolTip(title + "\n" + summary);
                if (id == selectedId) list->setCurrentItem(item);
            }
        }
        list->doItemsLayout();
        list->verticalScrollBar()->setValue(scroll);
    });
}

void ExperimentView::loadDetail(const int id) {
    const auto request = ++detailRequest;
    if (id != currentId) {
        currentExperiment = {};
        progressBar = nullptr;
        durationLabel = nullptr;
        heading->clear();
        statusLabel->clear();
        actionsButton->setEnabled(true);
        actionsButton->hide();
        detailScroll->hide();
        detailScroll->verticalScrollBar()->setValue(0);
        detailMessage->setText("Experiment wird geladen …");
        detailMessage->show();
    }
    currentId = id;
    pages->setCurrentWidget(detail);
    apiClient.requestExperiment(pathFor(id), "GET", {}, *this,
        [this, request](bool ok, int, const QJsonDocument &response) {
            if (request != detailRequest) return;
            if (!ok || !response.isObject()) {
                detailMessage->setText("Das Experiment konnte nicht geladen werden.");
                detailMessage->show();
                return;
            }
            detailMessage->hide();
            if (response.object() == currentExperiment) updateProgress();
            else showDetail(response.object());
        });
}

void ExperimentView::showDetail(const QJsonObject &experiment) {
    currentExperiment = experiment;
    const auto title = experiment["title"].toString();
    const auto status = experiment["status"].toString();
    const bool active = status == "active";
    const bool planned = status == "planned";
    heading->setText(title);
    for (const auto &entry : statuses) {
        if (status == entry.key) statusLabel->setText(entry.label);
    }
    actionsMenu->clear();
    if (planned) {
        actionsMenu->addAction(Icons::get(Icons::Play), "Experiment starten", this, [this] { runAction("start"); });
    }
    if (active) {
        actionsMenu->addAction(Icons::get(Icons::Check), "Experiment beenden", this, [this] { runAction("end"); });
    }
    if (status == "evaluating") {
        actionsMenu->addAction(Icons::get(Icons::Check), "Auswertung abschließen", this,
                               [this] { openForm(Form::Complete); });
    }
    actionsMenu->addAction(Icons::get(Icons::Edit), "Planung bearbeiten", this, [this] { openForm(Form::Plan); });
    if (status == "completed") {
        actionsMenu->addAction(Icons::get(Icons::Edit), "Auswertung bearbeiten", this,
                               [this] { openForm(Form::Evaluation); });
    }
    const int id = currentId;
    actionsMenu->addAction(Icons::get(Icons::Comments), "Kommentare", this, [this, id, title] {
        openComments(id, title);
    });
    if (planned || active) {
        actionsMenu->addSeparator();
        actionsMenu->addAction("Experiment abbrechen", this, [this] { runAction("cancel"); });
    }
    actionsButton->show();

    const int scroll = detailScroll->verticalScrollBar()->value();
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    const int margin = Theme::metric("spaceXl");
    layout->setContentsMargins(margin, Theme::metric("spaceMd"), margin, margin);
    layout->setSpacing(Theme::metric("spaceMd"));
    const auto timing = timingSummary(experiment);
    if (!timing.isEmpty()) {
        auto *timeLabel = plainLabel(timing, content);
        timeLabel->setStyleSheet(Theme::style("color: ${textSecondary};"));
        layout->addWidget(timeLabel);
    }
    progressBar = nullptr;
    durationLabel = nullptr;
    if (active && plannedDate(experiment, "planned_end_date").isValid()) {
        progressBar = new QProgressBar(content);
        progressBar->setAccessibleName("Zeitlicher Fortschritt");
        progressBar->setTextVisible(false);
        progressBar->setFixedHeight(Theme::metric("learningProgressHeight"));
        progressBar->setStyleSheet(Theme::style(Theme::learningProgress));
        layout->addWidget(progressBar);
        durationLabel = plainLabel({}, content);
        durationLabel->setStyleSheet(Theme::style("color: ${textSecondary};"));
        layout->addWidget(durationLabel);
        updateProgress();
    }

    if (active) addSection(*layout, experiment, rulesField);
    for (const auto &field : motivationFields) addSection(*layout, experiment, field);
    addSection(*layout, experiment, situationField);
    if (!active) addSection(*layout, experiment, rulesField);
    addSection(*layout, experiment, observationField);

    const auto assessment = assessmentText(experiment);
    const bool hasEvaluation = !assessment.isEmpty() || !experiment[resultField.key].toString().trimmed().isEmpty()
        || std::ranges::any_of(evaluationFields, [&experiment](const Field &field) {
            return !experiment[field.key].toString().trimmed().isEmpty();
        });
    if (hasEvaluation) {
        auto *line = new QFrame(content);
        line->setFixedHeight(Theme::metric("borderWidth"));
        line->setStyleSheet(Theme::style("background: ${borderSubtle};"));
        if (layout->count()) layout->addWidget(line);
        else delete line;
        addHeading(*layout, "Auswertung");
        addSection(*layout, experiment, resultField);
        if (!assessment.isEmpty()) layout->addWidget(plainLabel("Hypothesenbewertung · " + assessment, content));
        for (const auto &field : evaluationFields) addSection(*layout, experiment, field);
    }
    layout->addStretch(1);
    detailScroll->setWidget(content);
    detailScroll->show();
    layout->activate();
    detailScroll->verticalScrollBar()->setValue(scroll);
}

void ExperimentView::updateProgress() {
    if (!progressBar) return;
    const auto progress = experimentProgress(currentExperiment, QDateTime::currentDateTimeUtc());
    if (!progress) return;
    progressBar->setValue(progress->percent);
    durationLabel->setText("Bisher " + durationText(progress->elapsed) + " · Verbleibend " + durationText(progress->remaining));
}

void ExperimentView::openForm(const Form mode) {
    const int id = currentId;
    const bool creating = mode == Form::Create;
    const bool evaluation = mode == Form::Complete || mode == Form::Evaluation;
    const QByteArray method = creating || mode == Form::Complete ? "POST" : "PUT";
    const auto path = creating ? QString{} : pathFor(id) + (evaluation ? "/evaluation" : "");
    QString title;
    switch (mode) {
        case Form::Create: title = "Neues Experiment"; break;
        case Form::Plan: title = "Planung bearbeiten"; break;
        case Form::Complete: title = "Auswertung abschließen"; break;
        case Form::Evaluation: title = "Auswertung bearbeiten"; break;
    }
    ExperimentForm form(title, creating ? QJsonObject{} : currentExperiment, evaluation, this);
    if (creating) form.buttons->button(QDialogButtonBox::Save)->setText("Erstellen");
    if (mode == Form::Complete) form.buttons->button(QDialogButtonBox::Save)->setText("Abschließen");
    prepareFormDialog(form, *form.buttons, 520);
    connect(form.buttons, &QDialogButtonBox::accepted, &form, [&, this] {
        const auto error = form.validationError();
        form.showMessage(error);
        if (!error.isEmpty()) return;
        form.setSaving(true);
        apiClient.requestExperiment(path, method, form.values(), form,
            [this, &form, id, creating](bool ok, int status, const QJsonDocument &response) {
                if (!ok) {
                    form.setSaving(false);
                    form.showMessage(status == 409 ? "Der Status hat sich geändert. Öffne das Experiment erneut."
                                                   : "Die Änderung konnte nicht gespeichert werden.");
                    return;
                }
                form.accept();
                loadDetail(creating ? response.object()["id"].toInt() : id);
            });
    });
    execDialog(form);
}

void ExperimentView::runAction(const QString &action) {
    if (action == "cancel" && QMessageBox::question(this, "Experiment abbrechen",
            "Möchtest du dieses Experiment abbrechen?", QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
            != QMessageBox::Yes) return;

    const int id = currentId;
    actionsButton->setEnabled(false);
    apiClient.requestExperiment(pathFor(id) + '/' + action, "POST", {}, *this,
        [this, id](bool ok, int status, const QJsonDocument &) {
            if (id != currentId) return;
            actionsButton->setEnabled(true);
            if (!ok) {
                detailMessage->setText(status == 409 ? "Der Status des Experiments hat sich geändert."
                                                     : "Die Aktion konnte nicht ausgeführt werden.");
                detailMessage->show();
                if (status == 409) loadDetail(id);
                return;
            }
            loadDetail(id);
        });
}

void ExperimentView::openComments(const int id, const QString &title) {
    apiClient.getEntityComments(id, *this, [this, id, title](std::vector<Comment> comments) {
        showCommentsDialog(this, apiClient, id, "Kommentare – " + title, comments);
    });
}
