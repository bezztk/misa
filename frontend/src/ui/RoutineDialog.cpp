#include "RoutineDialog.h"
#include "DialogUtils.h"
#include "VersionHistoryDialog.h"
#include "../api/ApiClient.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimeZone>
#include <QVBoxLayout>

#include <algorithm>

namespace {

struct FrequencyOption {
    const char *key;
    const char *label;
    const char *plural;
};

constexpr FrequencyOption frequencies[]{
    {"DAILY", "Täglich", "Tage"},
    {"WEEKLY", "Wöchentlich", "Wochen"},
    {"MONTHLY", "Monatlich", "Monate"},
    {"YEARLY", "Jährlich", "Jahre"},
};

QString recurrenceFrequency(const QString &rule) {
    return rule.section(';', 0, 0).mid(5);
}

uint recurrenceInterval(const QString &rule) {
    return rule.contains(';') ? rule.section('=', 2, 2).toUInt() : 1;
}

QString recurrenceLabel(const QString &rule) {
    const auto key = recurrenceFrequency(rule);
    const auto &frequency = *std::ranges::find_if(frequencies, [&key](const FrequencyOption &option) {
        return key == option.key;
    });
    const uint interval = recurrenceInterval(rule);
    return interval == 1 ? QString::fromUtf8(frequency.label)
                         : QString("Alle %1 %2").arg(interval).arg(frequency.plural);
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

void showRoutineManagementDialog(QWidget *parent, ApiClient &apiClient) {
    std::vector<Routine> routines;
    QDialog dialog(parent);
    dialog.setWindowTitle("Routinen verwalten");
    auto *layout = new QVBoxLayout(&dialog);
    auto *status = new QLabel("Routinen werden geladen …", &dialog);
    layout->addWidget(status);

    auto *table = new QTableWidget(0, 3, &dialog);
    table->setHorizontalHeaderLabels({"Name", "Typ", "Wiederholung"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(table, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->button(QDialogButtonBox::Close)->setText("Schließen");
    auto *edit = buttons->addButton("Bearbeiten", QDialogButtonBox::ActionRole);
    auto *history = buttons->addButton("Versionshistorie", QDialogButtonBox::ActionRole);
    auto *remove = buttons->addButton("Löschen", QDialogButtonBox::ActionRole);
    edit->setEnabled(false);
    history->setEnabled(false);
    remove->setEnabled(false);
    layout->addWidget(buttons);

    QObject::connect(table, &QTableWidget::itemSelectionChanged, &dialog, [table, edit, history, remove] {
        const bool selected = !table->selectedItems().isEmpty();
        edit->setEnabled(selected);
        history->setEnabled(selected);
        remove->setEnabled(selected);
    });
    QObject::connect(edit, &QPushButton::clicked, &dialog, [&] {
        const auto routine = routines[table->currentRow()];
        if (const auto settings = showRoutineForm(&dialog, "Routine bearbeiten", "Speichern", routine.settings)) {
            apiClient.updateRoutine(routine.id, *settings);
        }
    });
    QObject::connect(history, &QPushButton::clicked, &dialog, [&] {
        const auto &routine = routines[table->currentRow()];
        showVersionHistoryDialog(&dialog, apiClient, routine.entityId, "Versionshistorie · " + routine.settings.name);
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        const auto routine = routines[table->currentRow()];
        QMessageBox confirmation(QMessageBox::Warning, "Routine löschen",
            QString("„%1“ und alle zugehörigen Kalendereinträge einschließlich vergangener Termine löschen?")
                .arg(routine.settings.name), QMessageBox::NoButton, &dialog);
        auto *confirm = confirmation.addButton("Löschen", QMessageBox::DestructiveRole);
        auto *cancel = confirmation.addButton("Abbrechen", QMessageBox::RejectRole);
        confirmation.setDefaultButton(cancel);
        confirmation.exec();
        if (confirmation.clickedButton() == confirm) {
            apiClient.deleteRoutine(routine.id);
        }
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(&apiClient, &ApiClient::routinesChanged, &dialog, [&apiClient] { apiClient.getRoutines(); });
    QObject::connect(&apiClient, &ApiClient::routinesReceived, &dialog, [&](const std::vector<Routine> &received) {
        table->clearSelection();
        routines = received;
        status->setText("Keine Routinen vorhanden.");
        status->setVisible(routines.empty());
        table->setRowCount(static_cast<int>(routines.size()));
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto &settings = routines[row].settings;
            table->setItem(row, 0, new QTableWidgetItem(settings.name));
            table->setItem(row, 1, new QTableWidgetItem(settings.systemRoutineTypeKey.isEmpty()
                ? "Standardroutine" : "Systemroutine"));
            table->setItem(row, 2, new QTableWidgetItem(recurrenceLabel(settings.recurrenceRule)));
        }
    });

    prepareDialog(dialog, 550);
    dialog.resize(580, 360);
    apiClient.getRoutines();
    dialog.exec();
}
