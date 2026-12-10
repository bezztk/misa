#include "RoutineDialog.h"
#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "NumberPicker.h"
#include "../api/ApiClient.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QTimeZone>

#include <algorithm>
#include <QLabel>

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

std::optional<RoutineSettings> showRoutineForm(
    QWidget *parent, ApiClient &apiClient, const QString &title, const QString &acceptText,
    const RoutineSettings &initial, const int routineId = 0
) {
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    auto *layout = new QFormLayout(&dialog);

    auto *name = new QLineEdit(initial.name, &dialog);
    name->setMaxLength(150);
    const bool workout = initial.systemRoutineTypeKey == "workout";
    name->setReadOnly(!initial.systemRoutineTypeKey.isEmpty() && !workout);
    auto *plan = new QComboBox(&dialog);
    if (workout) {
        plan->addItem("Trainingspläne werden geladen …");
        plan->setEnabled(false);
        layout->addRow("Trainingsplan", plan);
        apiClient.getWorkoutPlans(dialog, [plan, workoutPlanId = initial.workoutPlanId, routineId](auto plans) {
            plan->clear();
            if (plans) {
                for (const auto &entry : *plans) {
                    if (entry.routineId == 0 || entry.routineId == routineId) {
                        plan->addItem(entry.name, entry.entityId);
                    }
                }
            }
            if (plan->count() == 0) {
                plan->addItem(plans ? "Kein freier Trainingsplan verfügbar" : "Trainingspläne konnten nicht geladen werden");
                return;
            }
            plan->setEnabled(true);
            plan->setCurrentIndex(qMax(0, plan->findData(workoutPlanId)));
        });
        if (routineId == 0) {
            QObject::connect(plan, &QComboBox::currentIndexChanged, name, [plan, name] {
                if (plan->currentData().isValid() && !name->isModified()) name->setText(plan->currentText());
            });
        }
    } else {
        plan->hide();
    }
    layout->addRow("Name", name);

    auto *active = new QCheckBox("Aktiv", &dialog);
    active->setChecked(initial.isActive);
    layout->addRow("Status", active);

    auto *kind = new QComboBox(&dialog);
    kind->addItems({"Fest", "Flexibel"});
    kind->setCurrentIndex(initial.flexiblePeriod.isEmpty() ? 0 : 1);
    layout->addRow("Routineart", kind);

    auto *type = new QComboBox(&dialog);
    type->addItem("Erinnerung", false);
    type->addItem("Termin", true);
    type->setCurrentIndex(initial.estimatedDurationMinutes ? 1 : 0);
    layout->addRow("Art", type);

    auto *start = new DateTimeButton("Start auswählen", initial.startAt, &dialog);
    layout->addRow("Start", start);
    auto *startDate = new DateTimeButton("Startdatum auswählen",
        initial.startAt.date().startOfDay(initial.startAt.timeZone()), &dialog, DateTimeButton::Mode::Date);
    layout->addRow("Startdatum", startDate);

    auto *duration = new NumberPicker(&dialog);
    duration->setRange(1, std::max(1440, initial.estimatedDurationMinutes.value_or(30)));
    duration->setValue(initial.estimatedDurationMinutes.value_or(30));
    duration->setSuffix(" Minuten");
    layout->addRow("Dauer", duration);
    auto *frequency = new QComboBox(&dialog);
    for (const auto &option : frequencies) {
        frequency->addItem(option.label, option.key);
    }
    frequency->setCurrentIndex(qMax(0, frequency->findData(recurrenceFrequency(initial.recurrenceRule))));
    layout->addRow("Wiederholung", frequency);

    const uint initialInterval = recurrenceInterval(initial.recurrenceRule);
    auto *interval = new NumberPicker(&dialog);
    interval->setRange(1, std::max(999u, initialInterval));
    interval->setValue(initialInterval);
    layout->addRow("Intervall", interval);

    auto *period = new QComboBox(&dialog);
    period->addItem("Tag", "Daily");
    period->addItem("Woche", "Weekly");
    period->addItem("Monat", "Monthly");
    period->setCurrentIndex(qMax(0, period->findData(initial.flexiblePeriod)));
    layout->addRow("Zeitraum", period);

    auto *quota = new NumberPicker(&dialog);
    quota->setRange(1, std::max(1000, initial.occurrencesPerPeriod));
    quota->setValue(std::max(1, initial.occurrencesPerPeriod));
    layout->addRow("Ausführungen je Zeitraum", quota);

    auto *expiration = new QComboBox(&dialog);
    expiration->addItem("Bei der nächsten regulären Ausführung", "OnNextOccurrence");
    expiration->addItem("Am Ende des Ausführungszeitraums", "OnWindowEnd");
    expiration->addItem("Nie", "Never");
    expiration->setCurrentIndex(expiration->findData(initial.expirationPolicy));
    layout->addRow("Offene Ausführungen verfallen", expiration);

    auto *useEnd = new QCheckBox("Begrenzen", &dialog);
    useEnd->setChecked(initial.endOn.has_value());
    auto *end = new DateTimeButton("Enddatum auswählen",
        initial.endOn.value_or(initial.startAt.date()).startOfDay(initial.startAt.timeZone()),
        &dialog, DateTimeButton::Mode::Date);
    end->setEnabled(useEnd->isChecked());
    auto *endRow = new QHBoxLayout;
    endRow->addWidget(useEnd);
    endRow->addWidget(end, 1);
    layout->addRow("Enddatum", endRow);
    QObject::connect(useEnd, &QCheckBox::toggled, end, &QWidget::setEnabled);
    const auto updateEndRange = [kind, start, startDate, end] {
        const QDateTime startAt = (kind->currentIndex() == 1 ? startDate : start)->dateTime();
        end->setMinimumDateTime(startAt.date().startOfDay(startAt.timeZone()));
    };
    QObject::connect(start, &DateTimeButton::dateTimeChanged, &dialog, updateEndRange);
    QObject::connect(startDate, &DateTimeButton::dateTimeChanged, &dialog, updateEndRange);
    updateEndRange();

    auto *useCount = new QCheckBox("Begrenzen", &dialog);
    useCount->setChecked(initial.maxOccurrences.has_value());
    auto *count = new NumberPicker(&dialog);
    count->setRange(1, std::max(100000, initial.maxOccurrences.value_or(0)));
    count->setValue(initial.maxOccurrences.value_or(10));
    count->setEnabled(useCount->isChecked());
    auto *countRow = new QHBoxLayout;
    countRow->addWidget(useCount);
    countRow->addWidget(count, 1);
    layout->addRow("Maximale Anzahl", countRow);
    QObject::connect(useCount, &QCheckBox::toggled, count, &QWidget::setEnabled);

    const auto updateKind = [=] {
        const bool flexible = kind->currentIndex() == 1;
        layout->setRowVisible(type, !flexible);
        layout->setRowVisible(start, !flexible);
        layout->setRowVisible(startDate, flexible);
        layout->setRowVisible(frequency, !flexible);
        layout->setRowVisible(interval, !flexible);
        layout->setRowVisible(countRow, !flexible);
        layout->setRowVisible(period, flexible);
        layout->setRowVisible(quota, flexible);
        layout->setRowVisible(duration, flexible || type->currentData().toBool());
        updateEndRange();
    };
    QObject::connect(kind, &QComboBox::currentIndexChanged, &dialog, [=](const int index) {
        expiration->setCurrentIndex(index == 1 ? 1 : 2);
        updateKind();
    });
    QObject::connect(type, &QComboBox::currentIndexChanged, &dialog, updateKind);
    updateKind();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText(acceptText);
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto updateSave = [save, name, plan, workout] {
        save->setEnabled(!name->text().trimmed().isEmpty() && (!workout || plan->currentData().isValid()));
    };
    QObject::connect(name, &QLineEdit::textChanged, save, updateSave);
    QObject::connect(plan, &QComboBox::currentIndexChanged, save, updateSave);
    updateSave();
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addRow(buttons);
    prepareFormDialog(dialog, *buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }

    const bool flexible = kind->currentIndex() == 1;
    return RoutineSettings{
        .name = name->text().trimmed(),
        .systemRoutineTypeKey = initial.systemRoutineTypeKey,
        .workoutPlanId = plan->currentData().toInt(),
        .isActive = active->isChecked(),
        .recurrenceRule = QString("FREQ=%1;INTERVAL=%2")
            .arg(frequency->currentData().toString()).arg(static_cast<uint>(interval->value())),
        .startAt = (flexible ? startDate : start)->dateTime(),
        .endOn = useEnd->isChecked() ? std::optional(end->dateTime().date()) : std::nullopt,
        .maxOccurrences = !flexible && useCount->isChecked() ? std::optional(static_cast<int>(count->value())) : std::nullopt,
        .estimatedDurationMinutes = flexible || type->currentData().toBool()
            ? std::optional(static_cast<int>(duration->value())) : std::nullopt,
        .flexiblePeriod = flexible ? period->currentData().toString() : QString(),
        .occurrencesPerPeriod = flexible ? static_cast<int>(quota->value()) : 0,
        .expirationPolicy = expiration->currentData().toString()
    };
}

} // namespace

std::optional<RoutineSettings> showRoutineDialog(
    QWidget *parent, ApiClient &apiClient, const QDate selectedDate, const std::optional<SystemRoutineType> systemType
) {
    const QTimeZone zone("Europe/Berlin");
    const QDateTime now = QDateTime::currentDateTime(zone);
    const QDateTime start = selectedDate == now.date()
        ? now.addSecs(3600 - now.time().minute() * 60 - now.time().second())
        : QDateTime(selectedDate, QTime(9, 0), zone);
    return showRoutineForm(parent, apiClient, systemType ? "Systemroutine erstellen" : "Routine erstellen", "Erstellen", {
        .name = systemType && systemType->key != "workout" ? systemType->name : QString(),
        .systemRoutineTypeKey = systemType ? systemType->key : QString(),
        .recurrenceRule = "FREQ=DAILY;INTERVAL=1",
        .startAt = start,
        .estimatedDurationMinutes = 30
    });
}

void showRoutineEditDialog(QWidget *parent, ApiClient &apiClient, const Routine &routine) {
    if (const auto settings = showRoutineForm(parent, apiClient, "Routine bearbeiten", "Speichern",
                                              routine.settings, routine.id)) {
        apiClient.updateRoutine(routine.id, *settings);
    }
}
