#include "BodyProgressView.h"

#include "../api/ApiClient.h"
#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "GalleryView.h"
#include "SoundFeedback.h"
#include "UiLocale.h"
#include "resources/Icons.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleValidator>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <array>
#include <utility>

namespace {
struct MeasurementField {
    const char *label;
    const char *unit;
    std::optional<double> BodyMeasurement::*value;
};

constexpr std::array fields{
    MeasurementField{"Körpergewicht", "kg", &BodyMeasurement::weightKg},
    MeasurementField{"Körpergröße", "cm", &BodyMeasurement::heightCm},
    MeasurementField{"Halsumfang", "cm", &BodyMeasurement::neckCm},
    MeasurementField{"Schulterumfang", "cm", &BodyMeasurement::shoulderCm},
    MeasurementField{"Brustumfang", "cm", &BodyMeasurement::chestCm},
    MeasurementField{"Taillenumfang", "cm", &BodyMeasurement::waistCm},
    MeasurementField{"Hüftumfang", "cm", &BodyMeasurement::hipCm},
    MeasurementField{"Oberarmumfang angespannt", "cm", &BodyMeasurement::upperArmFlexedCm},
    MeasurementField{"Oberarmumfang entspannt", "cm", &BodyMeasurement::upperArmRelaxedCm},
    MeasurementField{"Unterarmumfang", "cm", &BodyMeasurement::forearmCm},
    MeasurementField{"Oberschenkelumfang", "cm", &BodyMeasurement::thighCm},
    MeasurementField{"Wadenumfang", "cm", &BodyMeasurement::calfCm}
};

class MeasurementDialog final : public QDialog {
public:
    using QDialog::QDialog;
    bool saving = false;

    void reject() override {
        if (!saving) QDialog::reject();
    }
};
}

BodyProgressView::BodyProgressView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    const int gap = Theme::metric("spaceMd");

    auto *tabs = new FeedbackTabBar(this);
    tabs->setStyleSheet(Theme::style(Theme::sectionTabs));
    tabs->setDrawBase(false);
    tabs->setExpanding(false);
    tabs->addTab("Körpermaße");
    tabs->addTab("Bilder und Videos");
    layout->addWidget(tabs);

    auto *pages = new QStackedWidget(this);
    layout->addWidget(pages, 1);
    connect(tabs, &QTabBar::currentChanged, pages, &QStackedWidget::setCurrentIndex);

    auto *measurementPage = new QWidget(pages);
    auto *measurementLayout = new QVBoxLayout(measurementPage);
    measurementLayout->setContentsMargins(gap, gap, gap, gap);
    auto *actions = new QHBoxLayout;
    create = new QPushButton(Icons::get(Icons::Add), "Maßformular erstellen", measurementPage);
    edit = new QPushButton(Icons::get(Icons::Edit), "Bearbeiten", measurementPage);
    remove = new QPushButton(Icons::get(Icons::Delete), "Löschen", measurementPage);
    actions->addWidget(create);
    actions->addWidget(edit);
    actions->addWidget(remove);
    actions->addStretch();
    measurementLayout->addLayout(actions);

    notice = new QLabel(measurementPage);
    measurementLayout->addWidget(notice);
    QStringList headers{"Messzeitpunkt"};
    for (const auto &field : fields) {
        headers.append(QString("%1 (%2)").arg(field.label, field.unit));
    }
    table = new QTableWidget(0, headers.size(), measurementPage);
    table->setHorizontalHeaderLabels(headers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    measurementLayout->addWidget(table, 1);
    pages->addWidget(measurementPage);

    auto *gallery = new GalleryView(apiClient, pages, true);
    pages->addWidget(gallery);
    connect(gallery, &GalleryView::videoRequested, this, &BodyProgressView::videoRequested);

    connect(create, &QPushButton::clicked, this, [this] {
        editMeasurement(BodyMeasurement{.measuredAt = QDateTime::currentDateTime()});
    });
    connect(edit, &QPushButton::clicked, this, [this] {
        if (table->currentRow() >= 0) editMeasurement(measurements.at(table->currentRow()));
    });
    connect(remove, &QPushButton::clicked, this, &BodyProgressView::deleteSelectedMeasurement);
    connect(table, &QTableWidget::itemSelectionChanged, this, &BodyProgressView::updateActions);
    connect(table, &QTableWidget::cellDoubleClicked, this, [this](const int row) {
        if (!loading) editMeasurement(measurements.at(row));
    });
    loadMeasurements();
}

void BodyProgressView::loadMeasurements() {
    loading = true;
    updateActions();
    notice->setText("Körpermaße werden geladen …");
    notice->show();
    apiClient.getBodyMeasurements(*this, [this](std::optional<std::vector<BodyMeasurement>> result) {
        loading = false;
        if (!result) {
            notice->setText("Die Körpermaße konnten nicht geladen werden.");
            updateActions();
            return;
        }
        table->setRowCount(0);
        measurements = std::move(*result);
        table->setRowCount(static_cast<int>(measurements.size()));
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto &measurement = measurements[row];
            table->setItem(row, 0, new QTableWidgetItem(
                germanUiLocale().toString(measurement.measuredAt, "dd.MM.yyyy, HH:mm")));
            for (int index = 0; index < static_cast<int>(fields.size()); ++index) {
                const auto &value = measurement.*(fields[index].value);
                table->setItem(row, index + 1, new QTableWidgetItem(
                    value ? germanUiLocale().toString(*value, 'f', 2) : QString()));
            }
        }
        notice->setText("Keine Maßformulare vorhanden");
        notice->setVisible(measurements.empty());
        updateActions();
    });
}

void BodyProgressView::updateActions() {
    const bool selected = !loading && table->selectionModel()->hasSelection();
    create->setEnabled(!loading);
    edit->setEnabled(selected);
    remove->setEnabled(selected);
}

void BodyProgressView::editMeasurement(BodyMeasurement measurement) {
    MeasurementDialog dialog(this);
    dialog.setWindowTitle(measurement.id ? "Maßformular bearbeiten" : "Maßformular erstellen");
    auto *layout = new QVBoxLayout(&dialog);
    auto *dateForm = new QFormLayout;
    auto *measuredAt = new DateTimeButton("Messzeitpunkt", measurement.measuredAt, &dialog);
    dateForm->addRow("Messzeitpunkt", measuredAt);
    layout->addLayout(dateForm);
    auto *columns = new QHBoxLayout;
    auto *left = new QFormLayout;
    auto *right = new QFormLayout;
    columns->addLayout(left, 1);
    columns->addLayout(right, 1);
    layout->addLayout(columns);

    QLocale locale = germanUiLocale();
    locale.setNumberOptions(QLocale::RejectGroupSeparator | QLocale::OmitGroupSeparator);
    std::array<QLineEdit *, fields.size()> editors{};
    for (size_t index = 0; index < fields.size(); ++index) {
        const auto &field = fields[index];
        auto *editor = new QLineEdit(&dialog);
        auto *validator = new QDoubleValidator(0.01, 99'999'999.99, 2, editor);
        validator->setNotation(QDoubleValidator::StandardNotation);
        validator->setLocale(locale);
        editor->setValidator(validator);
        editor->setClearButtonEnabled(true);
        if (const auto &value = measurement.*(field.value)) {
            editor->setText(locale.toString(*value, 'f', 2));
        }
        auto *form = index < fields.size() / 2 ? left : right;
        form->addRow(QString("%1 (%2)").arg(field.label, field.unit), editor);
        editors[index] = editor;
    }

    auto *status = new QLabel(&dialog);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto validate = [&] {
        bool valid = measuredAt->dateTime().isValid();
        for (auto *editor : editors) {
            valid = valid && (editor->text().isEmpty() || editor->hasAcceptableInput());
        }
        save->setEnabled(valid && !dialog.saving);
    };
    for (auto *editor : editors) {
        connect(editor, &QLineEdit::textChanged, &dialog, validate);
    }
    connect(measuredAt, &DateTimeButton::dateTimeChanged, &dialog, validate);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        measurement.measuredAt = measuredAt->dateTime();
        for (size_t index = 0; index < fields.size(); ++index) {
            auto *editor = editors[index];
            measurement.*(fields[index].value) = editor->text().isEmpty()
                ? std::nullopt : std::optional(locale.toDouble(editor->text()));
            editor->setEnabled(false);
        }
        dialog.saving = true;
        measuredAt->setEnabled(false);
        buttons->setEnabled(false);
        status->setText("Maßformular wird gespeichert …");
        status->show();
        apiClient.saveBodyMeasurement(measurement, dialog, [&](const bool saved) {
            dialog.saving = false;
            if (saved) {
                dialog.accept();
                return;
            }
            for (auto *editor : editors) editor->setEnabled(true);
            measuredAt->setEnabled(true);
            buttons->setEnabled(true);
            status->setText("Das Maßformular konnte nicht gespeichert werden.");
            validate();
        });
    });
    prepareFormDialog(dialog, *buttons, qMax(620, Theme::metric("dialogMinWidth")));
    validate();
    if (execDialog(dialog) == QDialog::Accepted) loadMeasurements();
}

void BodyProgressView::deleteSelectedMeasurement() {
    if (loading || !table->selectionModel()->hasSelection()) return;
    const int id = measurements.at(table->currentRow()).id;
    if (QMessageBox::question(this, "Maßformular löschen", "Dieses Maßformular löschen?",
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    loading = true;
    updateActions();
    apiClient.deleteBodyMeasurement(id, *this, [this](const bool success) {
        if (success) {
            loadMeasurements();
        } else {
            loading = false;
            updateActions();
        }
    });
}
