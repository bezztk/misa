#include "RoutineDialog.h"
#include "DialogUtils.h"
#include "../api/ApiClient.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimeZone>

#include <algorithm>
#include <utility>

namespace {

struct FrequencyOption {
    const char *key;
    const char *label;
};

constexpr FrequencyOption frequencies[]{
    {"DAILY", "Täglich"},
    {"WEEKLY", "Wöchentlich"},
    {"MONTHLY", "Monatlich"},
    {"YEARLY", "Jährlich"},
};

QString recurrenceFrequency(const QString &rule) {
    return rule.section(';', 0, 0).mid(5);
}

uint recurrenceInterval(const QString &rule) {
    return rule.contains(';') ? rule.section('=', 2, 2).toUInt() : 1;
}

using RoutineEdits = std::vector<std::pair<RoutineField, QJsonValue>>;

void saveRoutineFields(ApiClient &apiClient, const int id, RoutineEdits edits, const std::size_t index = 0) {
    if (index == edits.size()) {
        return;
    }
    const auto [field, value] = edits[index];
    apiClient.updateRoutineField(id, field, value,
        [&apiClient, id, edits = std::move(edits), index](const bool saved) mutable {
            if (saved) {
                saveRoutineFields(apiClient, id, std::move(edits), index + 1);
            }
        });
}

std::optional<RoutineSettings> showRoutineForm(
    QWidget *parent, const QString &title, const QString &acceptText, const RoutineSettings &initial
) {
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    auto *layout = new QFormLayout(&dialog);

    auto *name = new QLineEdit(initial.name, &dialog);
    name->setMaxLength(150);
    name->setReadOnly(!initial.systemRoutineTypeKey.isEmpty());
    layout->addRow("Name", name);

    auto *start = new QDateTimeEdit(&dialog);
    start->setTimeZone(initial.startAt.timeZone());
    start->setDateTime(initial.startAt);
    start->setDisplayFormat("dd.MM.yyyy HH:mm");
    start->setCalendarPopup(true);
    layout->addRow("Start", start);

    auto *duration = new QSpinBox(&dialog);
    duration->setRange(1, std::max(1440, initial.estimatedDurationMinutes));
    duration->setValue(initial.estimatedDurationMinutes);
    duration->setSuffix(" Minuten");
    layout->addRow("Dauer", duration);

    auto *frequency = new QComboBox(&dialog);
    for (const auto &option : frequencies) {
        frequency->addItem(option.label, option.key);
    }
    frequency->setCurrentIndex(frequency->findData(recurrenceFrequency(initial.recurrenceRule)));
    layout->addRow("Wiederholung", frequency);

    const uint initialInterval = recurrenceInterval(initial.recurrenceRule);
    auto *interval = new QDoubleSpinBox(&dialog);
    interval->setDecimals(0);
    interval->setRange(1, std::max(999u, initialInterval));
    interval->setValue(initialInterval);
    layout->addRow("Intervall", interval);

    auto *useEnd = new QCheckBox("Begrenzen", &dialog);
    useEnd->setChecked(initial.endOn.has_value());
    auto *end = new QDateEdit(initial.endOn.value_or(start->date()), &dialog);
    end->setDisplayFormat("dd.MM.yyyy");
    end->setCalendarPopup(true);
    end->setMinimumDate(start->date());
    end->setEnabled(useEnd->isChecked());
    auto *endRow = new QHBoxLayout;
    endRow->addWidget(useEnd);
    endRow->addWidget(end);
    layout->addRow("Enddatum", endRow);
    QObject::connect(useEnd, &QCheckBox::toggled, end, &QWidget::setEnabled);
    QObject::connect(start, &QDateTimeEdit::dateChanged, end, &QDateEdit::setMinimumDate);

    auto *useCount = new QCheckBox("Begrenzen", &dialog);
    useCount->setChecked(initial.maxOccurrences.has_value());
    auto *count = new QSpinBox(&dialog);
    count->setRange(1, std::max(100000, initial.maxOccurrences.value_or(0)));
    count->setValue(initial.maxOccurrences.value_or(10));
    count->setEnabled(useCount->isChecked());
    auto *countRow = new QHBoxLayout;
    countRow->addWidget(useCount);
    countRow->addWidget(count);
    layout->addRow("Maximale Anzahl", countRow);
    QObject::connect(useCount, &QCheckBox::toggled, count, &QWidget::setEnabled);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText(acceptText);
    save->setEnabled(!initial.name.trimmed().isEmpty());
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    QObject::connect(name, &QLineEdit::textChanged, save, [save](const QString &text) {
        save->setEnabled(!text.trimmed().isEmpty());
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addRow(buttons);
    prepareFormDialog(dialog, *buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }

    return RoutineSettings{
        .name = name->text().trimmed(),
        .systemRoutineTypeKey = initial.systemRoutineTypeKey,
        .recurrenceRule = QString("FREQ=%1;INTERVAL=%2")
            .arg(frequency->currentData().toString()).arg(static_cast<uint>(interval->value())),
        .startAt = start->dateTime(),
        .endOn = useEnd->isChecked() ? std::optional(end->date()) : std::nullopt,
        .maxOccurrences = useCount->isChecked() ? std::optional(count->value()) : std::nullopt,
        .estimatedDurationMinutes = duration->value()
    };
}

} // namespace

std::optional<RoutineSettings> showRoutineDialog(
    QWidget *parent, const QDate selectedDate, const std::optional<SystemRoutineType> systemType
) {
    const QTimeZone zone("Europe/Berlin");
    const QDateTime now = QDateTime::currentDateTime(zone);
    const QDateTime start = selectedDate == now.date()
        ? now.addSecs(3600 - now.time().minute() * 60 - now.time().second())
        : QDateTime(selectedDate, QTime(9, 0), zone);
    return showRoutineForm(parent, systemType ? "Systemroutine erstellen" : "Routine erstellen", "Erstellen", {
        .name = systemType ? systemType->name : QString(),
        .systemRoutineTypeKey = systemType ? systemType->key : QString(),
        .recurrenceRule = "FREQ=DAILY;INTERVAL=1",
        .startAt = start,
        .estimatedDurationMinutes = 30
    });
}

void showRoutineEditDialog(QWidget *parent, ApiClient &apiClient, const Routine &routine) {
    const auto &before = routine.settings;
    const auto after = showRoutineForm(parent, "Routine bearbeiten", "Speichern", before);
    if (!after) {
        return;
    }

    RoutineEdits edits;
    if (after->startAt != before.startAt) {
        edits.emplace_back(RoutineField::StartAt, after->startAt.toString("yyyy-MM-dd'T'HH:mm:ss"));
    }
    if (after->endOn != before.endOn) {
        edits.emplace_back(RoutineField::EndOn,
            after->endOn ? QJsonValue(after->endOn->toString(Qt::ISODate)) : QJsonValue(QJsonValue::Null));
    }
    if (edits.size() == 2 && before.endOn && after->startAt.date() > *before.endOn) {
        std::swap(edits[0], edits[1]);
    }
    if (after->name != before.name) {
        edits.emplace_back(RoutineField::Name, after->name);
    }
    if (recurrenceFrequency(after->recurrenceRule) != recurrenceFrequency(before.recurrenceRule)
        || recurrenceInterval(after->recurrenceRule) != recurrenceInterval(before.recurrenceRule)) {
        edits.emplace_back(RoutineField::RecurrenceRule, after->recurrenceRule);
    }
    if (after->maxOccurrences != before.maxOccurrences) {
        edits.emplace_back(RoutineField::MaxOccurrences,
            after->maxOccurrences ? QJsonValue(*after->maxOccurrences) : QJsonValue(QJsonValue::Null));
    }
    if (after->estimatedDurationMinutes != before.estimatedDurationMinutes) {
        edits.emplace_back(RoutineField::EstimatedDurationMinutes, after->estimatedDurationMinutes);
    }
    saveRoutineFields(apiClient, routine.id, std::move(edits));
}
