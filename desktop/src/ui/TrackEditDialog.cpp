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

    auto *variant = new QComboBox(&dialog);
    variant->addItem("Keine Variante", 0);
    for (const auto &option : details.variants) {
        variant->addItem(option.title, option.id);
    }
    variant->setCurrentIndex(qMax(0, variant->findData(details.fields.variantId.value_or(0))));
    form->addRow("&Variante", variant);

    auto *parentTrack = new QComboBox(&dialog);
    parentTrack->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    parentTrack->addItem("Kein Parent-Track", 0);
    for (const auto &option : details.parentTracks) {
        parentTrack->addItem(option.title, option.id);
    }
    parentTrack->setCurrentIndex(qMax(0, parentTrack->findData(details.fields.parentTrackId.value_or(0))));
    parentTrack->setEnabled(variant->currentIndex() > 0);
    form->addRow("&Parent-Track", parentTrack);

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
    QObject::connect(variant, &QComboBox::currentIndexChanged, &dialog, [parentTrack](const int index) {
        parentTrack->setEnabled(index > 0);
        if (index == 0) {
            parentTrack->setCurrentIndex(0);
        }
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const auto languageId = language->currentData();
        const int variantId = variant->currentData().toInt();
        const int parentTrackId = parentTrack->currentData().toInt();
        TrackEditFields fields{
            .title = title->text().trimmed(),
            .ratingId = std::nullopt,
            .languageId = languageId.isValid() ? std::optional{languageId.toInt()} : std::nullopt,
            .variantId = variantId != 0 ? std::optional{variantId} : std::nullopt,
            .parentTrackId = parentTrackId != 0 ? std::optional{parentTrackId} : std::nullopt,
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
        variant->setEnabled(false);
        parentTrack->setEnabled(false);
        genres->setEnabled(false);
        needsReview->setEnabled(false);
        apiClient.updateTrack(id, fields, [dialogGuard = QPointer(&dialog), save, title, rating, language,
                                           variant, parentTrack, genres, needsReview](const bool saved) {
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
                variant->setEnabled(true);
                parentTrack->setEnabled(variant->currentIndex() > 0);
                genres->setEnabled(true);
                needsReview->setEnabled(true);
            }
        });
    });
    title->setFocus();
    dialog.exec();
}
