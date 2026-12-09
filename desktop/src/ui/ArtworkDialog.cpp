#include "ArtworkDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace {
class ArtworkDialog final : public QDialog {
public:
    using QDialog::QDialog;
    bool saving = false;

    void reject() override {
        if (!saving) QDialog::reject();
    }
};
}

bool showArtworkDialog(QWidget *parent, ApiClient &apiClient, const int id,
                       const Artwork &artwork, const QString &filename) {
    ArtworkDialog dialog(parent);
    dialog.setWindowTitle(id ? "Kunstwerk bearbeiten" : "Kunstwerk hinzufügen");
    auto *layout = new QVBoxLayout(&dialog);
    auto *scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    layout->addWidget(scroll);
    auto *content = new QWidget(scroll);
    scroll->setWidget(content);
    auto *form = new QFormLayout(content);
    const auto textField = [content](QFormLayout &form, const QString &label, const QString &value) {
        auto *field = new QLineEdit(value, content);
        field->setMinimumHeight(Theme::metric("formFieldHeight"));
        form.addRow(label, field);
        return field;
    };

    QString localFile;
    auto *imageRow = new QHBoxLayout;
    auto *imageName = new QLineEdit(filename, content);
    imageName->setReadOnly(true);
    imageName->setPlaceholderText("Kein Bild ausgewählt");
    auto *chooseImage = new QPushButton(id ? "Bild ersetzen …" : "Bild auswählen …", content);
    imageRow->addWidget(imageName, 1);
    imageRow->addWidget(chooseImage);
    form->addRow("Bild", imageRow);

    auto *title = textField(*form, "Titel", artwork.title);
    auto *description = new QPlainTextEdit(artwork.description, content);
    description->setMinimumHeight(72);
    form->addRow("Beschreibung", description);
    auto *creationDate = textField(*form, "Entstehung", artwork.creationDate);
    creationDate->setPlaceholderText("z. B. um 1888 oder 1888–1890");
    const auto *location = textField(*form, "Standort", artwork.location);
    const auto *collection = textField(*form, "Museum oder Sammlung", artwork.collection);
    const auto *type = textField(*form, "Typ", artwork.type);
    const auto *medium = textField(*form, "Medium, Material und Technik", artwork.medium);
    const auto *source = textField(*form, "Quell-URL", artwork.sourceUrl);
    const auto *imageRights = textField(*form, "Bildrechte", artwork.imageRights);
    auto *artist = new QComboBox(content);
    artist->addItem("Keine Zuordnung", 0);
    if (artwork.personId) {
        artist->addItem("Zugeordnete Person", artwork.personId);
        artist->setCurrentIndex(1);
    }
    artist->setEnabled(false);
    form->addRow("Künstler", artist);
    apiClient.getPersons(dialog, [artist, personId = artwork.personId](auto persons) {
        if (!persons) {
            artist->setToolTip("Personen konnten nicht geladen werden.");
            artist->setEnabled(true);
            return;
        }
        artist->clear();
        artist->addItem("Keine Zuordnung", 0);
        addPersonChoices(*artist, *persons, [personId](const Person &person) {
            return person.categoryId == artistCategoryId || person.id == personId;
        });
        artist->setCurrentIndex(qMax(0, artist->findData(personId)));
        artist->setEnabled(true);
    });

    auto *status = new QLabel(&dialog);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    auto *cancel = buttons->button(QDialogButtonBox::Cancel);
    save->setText("Speichern");
    cancel->setText("Abbrechen");
    const auto refreshSave = [&] {
        save->setEnabled(!title->text().trimmed().isEmpty() && (id || !localFile.isEmpty()));
    };
    QObject::connect(chooseImage, &QPushButton::clicked, &dialog, [&] {
        const QString selected = showMediaFileDialog(&dialog, "Bild für Kunstwerk auswählen", MediaFileType::Image);
        if (selected.isEmpty()) return;
        localFile = selected;
        imageName->setText(QFileInfo(selected).fileName());
        refreshSave();
    });
    QObject::connect(title, &QLineEdit::textChanged, &dialog, refreshSave);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        dialog.saving = true;
        content->setEnabled(false);
        save->setEnabled(false);
        cancel->setEnabled(false);
        status->setText("Kunstwerk wird gespeichert …");
        status->show();
        apiClient.saveArtwork(id, Artwork{
            title->text().trimmed(), description->toPlainText().trimmed(), creationDate->text().trimmed(),
            location->text().trimmed(), collection->text().trimmed(), type->text().trimmed(),
            medium->text().trimmed(), source->text().trimmed(), imageRights->text().trimmed(),
            artist->currentData().toInt()
        }, localFile, dialog, [&](const bool saved) {
            dialog.saving = false;
            if (saved) {
                dialog.accept();
                return;
            }
            status->setText("Das Kunstwerk konnte nicht gespeichert werden.");
            content->setEnabled(true);
            cancel->setEnabled(true);
            refreshSave();
        });
    });

    prepareFormDialog(dialog, *buttons, 620);
    scroll->setMinimumHeight(qMin(520, content->sizeHint().height() + 8));
    refreshSave();
    title->setFocus();
    return execDialog(dialog) == QDialog::Accepted;
}
