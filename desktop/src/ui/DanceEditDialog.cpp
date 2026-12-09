#include "DanceEditDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
class DanceEditDialog final : public QDialog {
public:
    DanceEditDialog(QWidget *parent, ApiClient &apiClient, int entityId, const DanceFields &fields,
                    const std::vector<DanceMasteryLevel> &levels);

    DanceFields savedFields;

    void reject() override {
        if (!saving) QDialog::reject();
    }

private:
    void save();
    void setSaving(bool value);

    ApiClient &apiClient;
    int entityId;
    QWidget *formContents;
    QLineEdit *name;
    QCheckBox *favorite;
    QComboBox *currentLevel;
    QComboBox *targetLevel;
    QPlainTextEdit *notes;
    QLabel *status;
    QDialogButtonBox *buttons;
    bool saving = false;
};

DanceEditDialog::DanceEditDialog(QWidget *parent, ApiClient &apiClient, const int entityId,
                                 const DanceFields &fields, const std::vector<DanceMasteryLevel> &levels)
    : QDialog(parent), savedFields(fields), apiClient(apiClient), entityId(entityId) {
    setWindowTitle("Tanz bearbeiten");
    auto *layout = new QVBoxLayout(this);
    formContents = new QWidget(this);
    auto *form = new QFormLayout(formContents);
    form->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(formContents);

    name = new QLineEdit(fields.name, formContents);
    form->addRow("Name", name);
    favorite = new QCheckBox("Favorit", formContents);
    favorite->setChecked(fields.isFavorite);
    form->addRow(favorite);

    currentLevel = new QComboBox(formContents);
    targetLevel = new QComboBox(formContents);
    currentLevel->addItem("Keine Ist-Stufe");
    targetLevel->addItem("Kein Ziel");
    for (const auto &level : levels) {
        const auto label = QStringLiteral("%1 · %2").arg(level.id).arg(level.name);
        currentLevel->addItem(label, level.id);
        targetLevel->addItem(label, level.id);
    }
    currentLevel->setCurrentIndex(fields.currentLevelId ? currentLevel->findData(*fields.currentLevelId) : 0);
    targetLevel->setCurrentIndex(fields.targetLevelId ? targetLevel->findData(*fields.targetLevelId) : 0);
    form->addRow("Ist-Stufe", currentLevel);
    form->addRow("Soll-Stufe", targetLevel);

    notes = new QPlainTextEdit(fields.notes.value_or(QString{}), formContents);
    notes->setFixedHeight(Theme::metric("formFieldHeight") * 2);
    form->addRow("Notizen", notes);

    status = new QLabel(this);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);
    buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, this, &DanceEditDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &DanceEditDialog::reject);
    prepareFormDialog(*this, *buttons);
    name->setFocus();
}

void DanceEditDialog::setSaving(const bool value) {
    saving = value;
    formContents->setEnabled(!value);
    buttons->setEnabled(!value);
}

void DanceEditDialog::save() {
    const auto title = name->text().trimmed();
    if (title.isEmpty()) {
        status->setText("Bitte einen Namen eingeben.");
        status->show();
        name->setFocus();
        return;
    }

    const auto current = currentLevel->currentData();
    const auto target = targetLevel->currentData();
    const auto note = notes->toPlainText();
    savedFields = {
        .name = title,
        .isFavorite = favorite->isChecked(),
        .currentLevelId = current.isValid() ? std::optional{current.toInt()} : std::nullopt,
        .targetLevelId = target.isValid() ? std::optional{target.toInt()} : std::nullopt,
        .notes = note.isEmpty() ? std::nullopt : std::optional{note},
    };
    status->hide();
    setSaving(true);
    apiClient.updateDance(entityId, savedFields, *this, [this](const bool success) {
        if (success) {
            accept();
            return;
        }
        setSaving(false);
        status->setText("Der Tanz konnte nicht gespeichert werden.");
        status->show();
    });
}
}

std::optional<DanceFields> showDanceEditDialog(QWidget *parent, ApiClient &apiClient, const int entityId,
                                               const DanceFields &fields,
                                               const std::vector<DanceMasteryLevel> &levels) {
    DanceEditDialog dialog(parent, apiClient, entityId, fields, levels);
    if (execDialog(dialog) != QDialog::Accepted) return std::nullopt;
    return dialog.savedFields;
}
