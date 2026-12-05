#include "IdeaEditDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "GoalSelection.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>

void showIdeaEditDialog(QWidget *parent, ApiClient &apiClient, const Idea idea) {
    QDialog dialog(parent);
    const int id = idea.id;
    dialog.setWindowTitle("Idee bearbeiten");
    auto *layout = new QFormLayout(&dialog);
    auto *titleEdit = new QLineEdit(idea.title, &dialog);
    auto *contentEdit = new QPlainTextEdit(idea.content, &dialog);
    contentEdit->setMinimumHeight(180);
    layout->addRow("Titel", titleEdit);
    layout->addRow("Beschreibung", contentEdit);

    auto *phaseEdit = new QComboBox(&dialog);
    for (const MetadataItem &phase : apiClient.metadata().ideaPhases) {
        phaseEdit->addItem(phase.name, phase.id);
    }
    phaseEdit->setCurrentIndex(phaseEdit->findData(idea.phaseId));
    layout->addRow("Phase", phaseEdit);

    auto *contextEdit = new QComboBox(&dialog);
    contextEdit->addItem("Ohne Kontext", 0);
    for (const Context &context : apiClient.contexts()) {
        contextEdit->addItem(context.title, context.id);
    }
    contextEdit->setCurrentIndex(contextEdit->findData(idea.contextId.value_or(0)));
    layout->addRow("Kontext", contextEdit);
    auto *goalSelection = new GoalSelection(apiClient, *layout, *contextEdit, idea.id);

    auto *stateEdit = new QComboBox(&dialog);
    for (const MetadataItem &state : apiClient.metadata().ideaStates) {
        stateEdit->addItem(state.displayName.value_or(state.name), state.id);
    }
    stateEdit->setCurrentIndex(stateEdit->findData(idea.stateId));
    layout->addRow("Status", stateEdit);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Fertig");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    prepareFormDialog(dialog, *buttons, 600);
    if (execDialog(dialog, true) != QDialog::Accepted) {
        return;
    }

    const QString title = titleEdit->text().trimmed();
    if (!title.isEmpty() && title != idea.title) {
        apiClient.updateIdeaField(id, IdeaField::Title, title);
    }
    const QString content = contentEdit->toPlainText();
    if (content != idea.content) {
        apiClient.updateIdeaField(id, IdeaField::Content, content);
    }
    const int phaseId = phaseEdit->currentData().toInt();
    if (phaseId != idea.phaseId) {
        apiClient.updateIdeaField(id, IdeaField::PhaseId, phaseId);
    }
    const int stateId = stateEdit->currentData().toInt();
    if (stateId != idea.stateId) {
        apiClient.updateIdeaField(id, IdeaField::StateId, stateId);
    }
    const int contextId = contextEdit->currentData().toInt();
    if ((contextEdit->currentIndex() >= 0 && contextId != idea.contextId.value_or(0)) || goalSelection->hasChanged()) {
        apiClient.updateIdeaContext(id, contextId == 0 ? std::nullopt : std::optional(contextId),
                                    goalSelection->goalIds());
    }
}
