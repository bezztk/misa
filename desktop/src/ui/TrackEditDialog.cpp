#include "TrackEditDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "GenreSelector.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>

void showTrackEditDialog(QWidget *parent, ApiClient &apiClient, const int id, const TrackEditDetails &details) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Track bearbeiten");
    auto *form = new QFormLayout(&dialog);

    auto *title = new QLineEdit(details.fields.title, &dialog);
    form->addRow("&Anzeigetitel", title);
    auto *rating = new QComboBox(&dialog);
    rating->addItem("Keine Bewertung", 0);
    for (const auto &option : details.ratings) {
        rating->addItem(option.title, option.id);
    }
    rating->setCurrentIndex(qMax(0, rating->findData(details.fields.ratingId.value_or(0))));
    form->addRow("&Bewertung", rating);

    auto *language = new QComboBox(&dialog);
    language->addItem("Keine Sprache");
    for (const auto &option : details.languages) {
        language->addItem(option.title, option.id);
    }
    if (details.fields.languageId) {
        language->setCurrentIndex(language->findData(*details.fields.languageId));
    }
    form->addRow("&Sprache", language);

    auto *genres = new GenreSelector(details.genres, details.fields.genreIds, &dialog);
    form->addRow("Genres", genres);

    auto *needsReview = new QCheckBox("Überprüfung erforderlich", &dialog);
    needsReview->setChecked(details.fields.needsReview);
    form->addRow(needsReview);

    auto *buttons = new QDialogButtonBox(&dialog);
    auto *save = buttons->addButton("Speichern", QDialogButtonBox::AcceptRole);
    buttons->addButton("Abbrechen", QDialogButtonBox::RejectRole);
    prepareFormDialog(dialog, *buttons);
    save->setEnabled(!title->text().trimmed().isEmpty());

    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(title, &QLineEdit::textChanged, &dialog, [save](const QString &text) {
        save->setEnabled(!text.trimmed().isEmpty());
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const auto languageId = language->currentData();
        TrackEditFields fields{
            .title = title->text().trimmed(),
            .ratingId = std::nullopt,
            .languageId = languageId.isValid() ? std::optional{languageId.toInt()} : std::nullopt,
            .needsReview = needsReview->isChecked(),
            .genreIds = genres->selectedGenreIds(),
        };
        const int ratingId = rating->currentData().toInt();
        if (ratingId != 0) {
            fields.ratingId = ratingId;
        }
        save->setEnabled(false);
        title->setEnabled(false);
        rating->setEnabled(false);
        language->setEnabled(false);
        genres->setEnabled(false);
        needsReview->setEnabled(false);
        apiClient.updateTrack(id, fields, [dialogGuard = QPointer(&dialog), save, title, rating, language, genres, needsReview](const bool saved) {
            if (!dialogGuard) {
                return;
            }
            if (saved) {
                dialogGuard->accept();
            } else {
                save->setEnabled(true);
                title->setEnabled(true);
                rating->setEnabled(true);
                language->setEnabled(true);
                genres->setEnabled(true);
                needsReview->setEnabled(true);
            }
        });
    });
    title->setFocus();
    dialog.exec();
}
