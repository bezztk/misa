#include "WorkoutPlanView.h"

#include "../api/ApiClient.h"
#include "CatalogWidgets.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "UiLocale.h"
#include "resources/Icons.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace {

void editExercise(QWidget *parent, ApiClient &apiClient, const int planId, WorkoutPlanExercise exercise,
                  const int exerciseCount) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Übung bearbeiten – " + exercise.name);
    auto *form = new QFormLayout(&dialog);
    auto *position = new QComboBox(&dialog);
    position->addItem(QStringLiteral("Position %1 beibehalten").arg(exercise.position), 0);
    for (int target = 1; target <= exerciseCount; ++target) {
        if (target != exercise.position) position->addItem(QString::number(target), target);
    }
    position->setEnabled(exerciseCount > 1);
    form->addRow("Position", position);

    auto *prescription = new QLineEdit(exercise.prescription, &dialog);
    prescription->setMaxLength(150);
    prescription->setPlaceholderText("z. B. 3 × 10, 3 × 1 min oder 5 km");
    form->addRow("Trainingsvorgabe", prescription);

    auto *useWeight = new QCheckBox("Angeben", &dialog);
    useWeight->setChecked(exercise.weightKg.has_value());
    auto *weight = new QDoubleSpinBox(&dialog);
    weight->setLocale(germanUiLocale());
    weight->setDecimals(2);
    weight->setRange(0, 99'999'999.99);
    weight->setValue(exercise.weightKg.value_or(0.0));
    weight->setSuffix(" kg");
    weight->setEnabled(useWeight->isChecked());
    auto *weightRow = new QHBoxLayout;
    weightRow->addWidget(useWeight);
    weightRow->addWidget(weight, 1);
    form->addRow("Referenzgewicht", weightRow);
    auto *weightHint = new QLabel("Ein ungefährer Richtwert für dein aktuelles Trainingsgewicht.", &dialog);
    weightHint->setWordWrap(true);
    weightHint->setStyleSheet(Theme::style("color: ${textSecondary};"));
    form->addRow(QString(), weightHint);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto updateSave = [useWeight, weight, save] {
        save->setEnabled(!useWeight->isChecked() || weight->hasAcceptableInput());
    };
    QObject::connect(useWeight, &QCheckBox::toggled, weight, &QWidget::setEnabled);
    QObject::connect(useWeight, &QCheckBox::toggled, save, updateSave);
    QObject::connect(weight, &QDoubleSpinBox::textChanged, save, updateSave);
    updateSave();
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    prepareFormDialog(dialog, *buttons);
    if (execDialog(dialog) != QDialog::Accepted) return;

    exercise.prescription = prescription->text().trimmed();
    exercise.weightKg = useWeight->isChecked() ? std::optional(weight->value()) : std::nullopt;
    apiClient.updateWorkoutPlanExercise(planId, exercise, position->currentData().toInt());
}

}

WorkoutPlanView::WorkoutPlanView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    const int gap = Theme::metric("spaceMd");
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    plans = createCatalogSidebarList(this, "Trainingspläne");
    plans->setFixedWidth(catalogSidebarWidth);
    plans->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(plans);
    auto *divider = new QWidget(this);
    divider->setFixedWidth(Theme::metric("borderWidth"));
    divider->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    layout->addWidget(divider);

    auto *content = new QVBoxLayout;
    content->setContentsMargins(gap, gap, gap, gap);
    status = new QLabel("Trainingspläne werden geladen …", this);
    status->setWordWrap(true);
    content->addWidget(status);
    exerciseList = new QListWidget(this);
    exerciseList->setAccessibleName("Übungen im Trainingsplan");
    exerciseList->setFrameShape(QFrame::NoFrame);
    exerciseList->setStyleSheet(Theme::style(Theme::flatList));
    exerciseList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    exerciseList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    exerciseList->setMouseTracking(true);
    exerciseList->setContextMenuPolicy(Qt::CustomContextMenu);
    content->addWidget(exerciseList, 1);
    layout->addLayout(content, 1);

    connect(plans, &QListWidget::currentItemChanged, this, &WorkoutPlanView::loadExercises);
    connect(plans, &QListWidget::customContextMenuRequested, this, &WorkoutPlanView::showPlanMenu);
    connect(exerciseList, &QListWidget::customContextMenuRequested, this, &WorkoutPlanView::showExerciseMenu);
    connect(&apiClient, &ApiClient::workoutPlansChanged, this, &WorkoutPlanView::reloadPlans);
    connect(&apiClient, &ApiClient::routineCreated, this, &WorkoutPlanView::reloadPlans);
    connect(&apiClient, &ApiClient::routinesChanged, this, &WorkoutPlanView::reloadPlans);
    connect(&apiClient, &ApiClient::workoutPlanExercisesChanged, this, [this](const int planId) {
        if (planId == selectedPlanId()) loadExercises();
    });
    reloadPlans();
}

void WorkoutPlanView::selectPlan(const int planId) {
    requestedPlanId = planId;
    reloadPlans();
}

int WorkoutPlanView::selectedPlanId() const {
    const auto *current = plans->currentItem();
    return current ? current->data(Qt::UserRole).toInt() : 0;
}

void WorkoutPlanView::reloadPlans() {
    const auto request = ++planRequest;
    apiClient.getWorkoutPlans(*this, [this, request](auto entries) {
        if (request != planRequest) return;
        if (!entries) {
            status->setText("Trainingspläne konnten nicht geladen werden.");
            status->show();
            return;
        }
        const int previous = selectedPlanId();
        const int preferred = requestedPlanId ? std::exchange(requestedPlanId, 0) : previous;
        planEntries = std::move(*entries);
        {
            const QSignalBlocker blocker(plans);
            plans->clear();
            QListWidgetItem *selected = nullptr;
            for (const auto &plan : planEntries) {
                auto *item = new QListWidgetItem(plan.name, plans);
                item->setData(Qt::UserRole, plan.entityId);
                item->setToolTip(plan.name);
                if (plan.entityId == preferred) selected = item;
            }
            plans->setCurrentItem(selected ? selected : plans->item(0));
        }
        if (previous != selectedPlanId() || selectedPlanId() == 0) loadExercises();
    });
}

void WorkoutPlanView::loadExercises() {
    const auto request = ++exerciseRequest;
    const int planId = selectedPlanId();
    exercises.clear();
    exerciseList->clear();
    status->show();
    if (planId == 0) {
        status->setText("Keine Trainingspläne vorhanden.");
        return;
    }
    status->setText("Übungen werden geladen …");
    apiClient.getWorkoutPlanExercises(planId, *this, [this, request](auto entries) {
        if (request != exerciseRequest) return;
        if (!entries) {
            status->setText("Die Übungen konnten nicht geladen werden.");
            return;
        }
        exercises = std::move(*entries);
        status->setText("Dieser Plan enthält noch keine Übungen. Übungen lassen sich im Übungskatalog hinzufügen.");
        status->setVisible(exercises.empty());
        for (const auto &exercise : exercises) addExerciseRow(exercise);
    });
}

void WorkoutPlanView::addExerciseRow(const WorkoutPlanExercise &exercise) {
    constexpr int previewSize = 112;
    const int gap = Theme::metric("spaceMd");
    const auto title = QStringLiteral("%1. %2").arg(exercise.position).arg(exercise.name);
    auto *item = new QListWidgetItem(exerciseList);
    item->setData(Qt::AccessibleTextRole, title);
    item->setSizeHint(QSize(0, previewSize + 2 * gap));
    auto *row = new QWidget(exerciseList->viewport());
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(gap, gap, gap, gap);
    layout->setSpacing(Theme::metric("spaceLg"));

    auto *preview = new QToolButton(row);
    preview->setIcon(Icons::get(Icons::Images));
    preview->setIconSize(QSize(previewSize, previewSize));
    preview->setFixedSize(previewSize, previewSize);
    preview->setCursor(Qt::PointingHandCursor);
    preview->setToolTip("Übungsdetails öffnen");
    preview->setAccessibleName("Übungsdetails öffnen – " + exercise.name);
    preview->setStyleSheet(Theme::style(Theme::flatToolButton));
    connect(preview, &QToolButton::clicked, this, [this, exerciseId = exercise.exerciseId, name = exercise.name] {
        emit exerciseRequested(exerciseId, name);
    });
    apiClient.getMediaThumbnail(exercise.imageAssetId, *preview, [preview](const QPixmap &pixmap) {
        if (!pixmap.isNull()) preview->setIcon(QIcon(pixmap));
    });
    layout->addWidget(preview);

    auto *text = new QVBoxLayout;
    text->setSpacing(Theme::metric("spaceXs"));
    text->addStretch();
    auto *name = new ElidedLabel(title, row);
    name->setToolTip(exercise.name);
    name->setStyleSheet(Theme::style("font-size: ${fontHeading}px; font-weight: ${fontWeightEmphasis};"));
    text->addWidget(name);
    if (!exercise.prescription.isEmpty()) {
        auto *tag = new ElidedLabel(exercise.prescription, row);
        tag->setToolTip(exercise.prescription);
        tag->setStyleSheet(Theme::style(R"(
            background: ${accent};
            color: ${textOnAction};
            border-radius: ${radiusSm}px;
            padding: ${spaceXs}px ${spaceSm}px;
            font-weight: ${fontWeightEmphasis};
        )"));
        text->addWidget(tag, 0, Qt::AlignLeft);
    }
    if (exercise.weightKg) {
        const QString weight = QStringLiteral("Referenzgewicht ca. %1 kg")
            .arg(germanUiLocale().toString(*exercise.weightKg, 'f', 2));
        auto *reference = new ElidedLabel(weight, row);
        reference->setToolTip(weight);
        reference->setStyleSheet(Theme::style("color: ${textSecondary};"));
        text->addWidget(reference);
    }
    text->addStretch();
    layout->addLayout(text, 1);
    exerciseList->setItemWidget(item, row);

    row->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(row, &QWidget::customContextMenuRequested, this, [this, row](const QPoint &position) {
        showExerciseMenu(row->mapTo(exerciseList->viewport(), position));
    });
}

void WorkoutPlanView::showPlanMenu(const QPoint &position) {
    const int row = plans->row(plans->itemAt(position));
    if (row < 0) return;
    const auto plan = planEntries[row];
    QMenu menu(this);
    const auto *rename = menu.addAction(Icons::get(Icons::Edit), "Umbenennen");
    auto *remove = menu.addAction(Icons::get(Icons::Delete),
        plan.routineId ? "Löschen · Mit einer Routine verknüpft" : "Löschen");
    remove->setEnabled(plan.routineId == 0);
    const auto *selected = menu.exec(plans->viewport()->mapToGlobal(position));
    if (selected == rename) {
        const auto name = showTextInputDialog(this, "Trainingsplan umbenennen", "Name", "Speichern", plan.name);
        if (name && !name->trimmed().isEmpty()) apiClient.renameWorkoutPlan(plan.entityId, name->trimmed());
    } else if (selected == remove) {
        QMessageBox confirmation(QMessageBox::Warning, "Trainingsplan löschen",
            QStringLiteral("„%1“ löschen?").arg(plan.name), QMessageBox::NoButton, this);
        auto *confirm = confirmation.addButton("Löschen", QMessageBox::DestructiveRole);
        auto *cancel = confirmation.addButton("Abbrechen", QMessageBox::RejectRole);
        confirmation.setDefaultButton(cancel);
        confirmation.exec();
        if (confirmation.clickedButton() == confirm) apiClient.deleteWorkoutPlan(plan.entityId);
    }
}

void WorkoutPlanView::showExerciseMenu(const QPoint &position) {
    const int row = exerciseList->row(exerciseList->itemAt(position));
    if (row < 0) return;
    const int planId = selectedPlanId();
    const auto exercise = exercises[row];
    const int exerciseCount = static_cast<int>(exercises.size());
    QMenu menu(this);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Aus Trainingsplan entfernen");
    const auto *selected = menu.exec(exerciseList->viewport()->mapToGlobal(position));
    if (selected == edit) {
        editExercise(this, apiClient, planId, exercise, exerciseCount);
    } else if (selected == remove) {
        apiClient.removeWorkoutPlanExercise(planId, exercise.exerciseId);
    }
}
