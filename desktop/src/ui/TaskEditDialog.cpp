#include "TaskEditDialog.h"
#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "GoalSelection.h"

#include "../api/ApiClient.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>

static constexpr int WITHOUT_CONTEXT = 0;

static QComboBox *createRatingSelection(
    QWidget *parent,
    const std::vector<MetadataItem> &levels,
    const std::optional<int> selectedId = std::nullopt
) {
    auto *selection = new QComboBox(parent);
    selection->addItem("Nicht bewertet");
    for (const MetadataItem &level : levels) {
        selection->addItem(*level.description, level.id);
    }
    if (selectedId) {
        selection->setCurrentIndex(qMax(0, selection->findData(*selectedId)));
    }
    return selection;
}

static std::optional<int> selectedRating(const QComboBox &selection) {
    const QVariant data = selection.currentData();
    return data.isValid() ? std::optional{data.toInt()} : std::nullopt;
}

static QComboBox *createContextSelection(
    QWidget *parent,
    const std::vector<Context> &contexts,
    const int selectedId
) {
    auto *selection = new QComboBox(parent);
    selection->addItem("Ohne Kontext", WITHOUT_CONTEXT);
    for (const Context &context : contexts) {
        selection->addItem(context.title, context.id);
    }
    selection->setCurrentIndex(qMax(0, selection->findData(selectedId)));
    return selection;
}

static std::vector<int> selectedContextIds(const QComboBox &selection) {
    const int id = selection.currentData().toInt();
    return id == WITHOUT_CONTEXT ? std::vector<int>{} : std::vector<int>{id};
}

static DateTimeButton *createDueDate(QWidget *row, const QDateTime &dueAt = {}) {
    auto *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(8);

    auto *dueDate = new DateTimeButton("Fälligkeit auswählen", dueAt, row);
    auto *clear = createRemoveButton(row, "Fälligkeit entfernen");
    clear->setEnabled(dueAt.isValid());
    QObject::connect(clear, &QToolButton::clicked, dueDate, [dueDate] {
        dueDate->setDateTime({});
    });
    QObject::connect(dueDate, &DateTimeButton::dateTimeChanged, clear, [dueDate, clear] {
        clear->setEnabled(dueDate->dateTime().isValid());
    });
    rowLayout->addWidget(dueDate, 1);
    rowLayout->addWidget(clear);
    row->setFocusProxy(dueDate);
    return dueDate;
}

void showTaskCreateDialog(
    QWidget *parent,
    ApiClient &apiClient,
    const int selectedContextId,
    const std::optional<int> domainNodeId
) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Aufgabe erstellen");
    auto *layout = new QFormLayout(&dialog);

    auto *nameEdit = new QLineEdit(&dialog);
    layout->addRow("&Name", nameEdit);

    QComboBox *contextSelection = nullptr;
    if (!domainNodeId) {
        contextSelection = createContextSelection(&dialog, apiClient.contexts(), selectedContextId);
        layout->addRow("&Kontext", contextSelection);
    }

    const auto &metadata = apiClient.metadata();
    auto *importanceEdit = createRatingSelection(&dialog, metadata.importanceLevels);
    auto *urgencyEdit = createRatingSelection(&dialog, metadata.urgencyLevels);
    layout->addRow("&Wichtigkeit", importanceEdit);
    layout->addRow("&Dringlichkeit", urgencyEdit);
    auto *dueDateRow = new QWidget(&dialog);
    const auto *dueDate = createDueDate(dueDateRow);
    layout->addRow("&Fälligkeit", dueDateRow);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Erstellen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    nameEdit->setFocus();

    if (execDialog(dialog) != QDialog::Accepted || nameEdit->text().trimmed().isEmpty()) {
        return;
    }

    apiClient.createTask(CreateTask{
        .name = nameEdit->text().trimmed(),
        .contextIds = contextSelection ? selectedContextIds(*contextSelection) : std::vector<int>{},
        .importanceId = selectedRating(*importanceEdit),
        .urgencyId = selectedRating(*urgencyEdit),
        .domainNodeId = domainNodeId,
        .dueAt = dueDate->dateTime()
    });
}

void showTaskEditDialog(
    QWidget *parent,
    ApiClient &apiClient,
    const Task task
) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Aufgabe bearbeiten");
    auto *layout = new QFormLayout(&dialog);

    auto *nameEdit = new QLineEdit(task.name, &dialog);
    layout->addRow("Name", nameEdit);

    const int contextId = task.contextIds.empty() ? WITHOUT_CONTEXT : task.contextIds.front();
    auto *contextSelection = createContextSelection(&dialog, apiClient.contexts(), contextId);
    if (task.domainNodeId) {
        contextSelection->setEnabled(false);
        contextSelection->setToolTip("Kontext des Knowledge Nodes");
    }
    layout->addRow("Kontext", contextSelection);
    auto *goalSelection = new GoalSelection(apiClient, *layout, *contextSelection, task.id);

    auto *stateEdit = new QComboBox(&dialog);
    for (const MetadataItem &state : apiClient.metadata().systemTaskStates) {
        stateEdit->addItem(state.displayName.value_or(state.name), state.id);
    }
    stateEdit->setCurrentIndex(stateEdit->findData(task.stateId));
    layout->addRow("Status", stateEdit);

    const auto &metadata = apiClient.metadata();
    auto *importanceEdit = createRatingSelection(&dialog, metadata.importanceLevels, task.importanceId);
    auto *urgencyEdit = createRatingSelection(&dialog, metadata.urgencyLevels, task.urgencyId);
    layout->addRow("&Wichtigkeit", importanceEdit);
    layout->addRow("&Dringlichkeit", urgencyEdit);
    auto *dueDateRow = new QWidget(&dialog);
    const auto *dueDate = createDueDate(dueDateRow, task.dueAt);
    layout->addRow("&Fälligkeit", dueDateRow);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Fertig");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    prepareFormDialog(dialog, *buttons);
    if (execDialog(dialog, true) != QDialog::Accepted) {
        return;
    }

    const QString name = nameEdit->text().trimmed();
    const int stateId = stateEdit->currentData().toInt();
    const bool stateChanged = stateId != task.stateId;
    if (!name.isEmpty() && name != task.name) {
        apiClient.updateTaskField(task.id, TaskField::Name, name,
            [&apiClient, id = task.id, stateId, stateChanged](bool) {
                if (stateChanged) apiClient.updateTaskField(id, TaskField::StateId, stateId);
            });
    } else if (stateChanged) {
        apiClient.updateTaskField(task.id, TaskField::StateId, stateId);
    }

    apiClient.updateTaskRatings(task, selectedRating(*importanceEdit), selectedRating(*urgencyEdit));

    const QDateTime dueAt = dueDate->dateTime();
    if (dueAt != task.dueAt) {
        const QJsonValue value = dueAt.isValid()
            ? QJsonValue(dueAt.toUTC().toString(Qt::ISODateWithMs))
            : QJsonValue(QJsonValue::Null);
        apiClient.updateTaskField(task.id, TaskField::DueAt, value);
    }

    const auto contextIds = selectedContextIds(*contextSelection);
    if ((!task.domainNodeId && contextIds != task.contextIds) || goalSelection->hasChanged()) {
        apiClient.updateTaskContexts(task.id, contextIds, goalSelection->goalIds());
    }
}
