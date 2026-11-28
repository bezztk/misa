#include "RoutineDialog.h"
#include "DialogUtils.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimeZone>

std::optional<CreateRoutine> showRoutineDialog(QWidget *parent, const QDate selectedDate) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Routine erstellen");
    auto *layout = new QFormLayout(&dialog);

    auto *name = new QLineEdit(&dialog);
    name->setMaxLength(150);
    layout->addRow("Name", name);

    const QTimeZone zone("Europe/Berlin");
    const QDateTime now = QDateTime::currentDateTime(zone);
    const QDateTime initialStart = selectedDate == now.date()
        ? now.addSecs(3600 - now.time().minute() * 60 - now.time().second())
        : QDateTime(selectedDate, QTime(9, 0), zone);
    auto *start = new QDateTimeEdit(&dialog);
    start->setTimeZone(zone);
    start->setDateTime(initialStart);
    start->setDisplayFormat("dd.MM.yyyy HH:mm");
    start->setCalendarPopup(true);
    layout->addRow("Start", start);

    auto *duration = new QSpinBox(&dialog);
    duration->setRange(1, 1440);
    duration->setValue(30);
    duration->setSuffix(" Minuten");
    layout->addRow("Dauer", duration);

    auto *frequency = new QComboBox(&dialog);
    frequency->addItem("Täglich", "DAILY");
    frequency->addItem("Wöchentlich", "WEEKLY");
    frequency->addItem("Monatlich", "MONTHLY");
    frequency->addItem("Jährlich", "YEARLY");
    layout->addRow("Wiederholung", frequency);

    auto *interval = new QSpinBox(&dialog);
    interval->setRange(1, 999);
    layout->addRow("Intervall", interval);

    auto *useEnd = new QCheckBox("Begrenzen", &dialog);
    auto *end = new QDateEdit(start->date(), &dialog);
    end->setDisplayFormat("dd.MM.yyyy");
    end->setCalendarPopup(true);
    end->setMinimumDate(start->date());
    end->setEnabled(false);
    auto *endRow = new QHBoxLayout;
    endRow->addWidget(useEnd);
    endRow->addWidget(end);
    layout->addRow("Enddatum", endRow);
    QObject::connect(useEnd, &QCheckBox::toggled, end, &QWidget::setEnabled);
    QObject::connect(start, &QDateTimeEdit::dateChanged, end, &QDateEdit::setMinimumDate);

    auto *useCount = new QCheckBox("Begrenzen", &dialog);
    auto *count = new QSpinBox(&dialog);
    count->setRange(1, 100000);
    count->setValue(10);
    count->setEnabled(false);
    auto *countRow = new QHBoxLayout;
    countRow->addWidget(useCount);
    countRow->addWidget(count);
    layout->addRow("Maximale Anzahl", countRow);
    QObject::connect(useCount, &QCheckBox::toggled, count, &QWidget::setEnabled);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Erstellen");
    save->setEnabled(false);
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

    return CreateRoutine{
        .name = name->text().trimmed(),
        .recurrenceRule = QString("FREQ=%1;INTERVAL=%2")
            .arg(frequency->currentData().toString()).arg(interval->value()),
        .startAt = start->dateTime(),
        .endOn = useEnd->isChecked() ? std::optional(end->date()) : std::nullopt,
        .maxOccurrences = useCount->isChecked() ? std::optional(count->value()) : std::nullopt,
        .estimatedDurationMinutes = duration->value()
    };
}
