#include "TrackEditDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "UiLocale.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>

#include <algorithm>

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

    auto *genres = new QListWidget(&dialog);
    genres->setMaximumHeight(120);
    for (const auto &genre : details.genres) {
        auto *item = new QListWidgetItem(genre.title, genres);
        item->setData(Qt::UserRole, genre.id);
        const auto &selected = details.fields.genreIds;
        item->setCheckState(std::ranges::find(selected, genre.id) != selected.end() ? Qt::Checked : Qt::Unchecked);
    }
    if (!details.genres.empty()) {
        form->addRow("&Genres", genres);
    } else {
        genres->hide();
    }

    auto *needsReview = new QCheckBox("Überprüfung erforderlich", &dialog);
    needsReview->setChecked(details.fields.needsReview);
    form->addRow(needsReview);

    const auto addSourceField = [form, &dialog](const QString &name, const QString &value) {
        auto *label = new QLabel(value.isEmpty() ? QString("—") : value, &dialog);
        label->setTextFormat(Qt::PlainText);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);
        form->addRow(name, label);
    };
    const auto &locale = germanUiLocale();
    const QDate date = QDate::fromString(details.uploadDate, "yyyyMMdd");
    addSourceField("YouTube-Originaltitel", details.originalTitle);
    addSourceField("Upload-Datum", locale.toString(date, QLocale::ShortFormat));
    addSourceField("YouTube-Kanal", details.channelUrl);
    addSourceField("Aufrufe", details.viewCount ? locale.toString(*details.viewCount) : QString{});
    addSourceField("Likes", details.likeCount ? locale.toString(*details.likeCount) : QString{});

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
        TrackEditFields fields{
            .title = title->text().trimmed(),
            .ratingId = std::nullopt,
            .needsReview = needsReview->isChecked(),
            .genreIds = {},
        };
        const int ratingId = rating->currentData().toInt();
        if (ratingId != 0) {
            fields.ratingId = ratingId;
        }
        for (int row = 0; row < genres->count(); ++row) {
            const auto *item = genres->item(row);
            if (item->checkState() == Qt::Checked) {
                fields.genreIds.push_back(item->data(Qt::UserRole).toInt());
            }
        }

        save->setEnabled(false);
        title->setEnabled(false);
        rating->setEnabled(false);
        genres->setEnabled(false);
        needsReview->setEnabled(false);
        apiClient.updateTrack(id, fields, [dialogGuard = QPointer(&dialog), save, title, rating, genres, needsReview](const bool saved) {
            if (!dialogGuard) {
                return;
            }
            if (saved) {
                dialogGuard->accept();
            } else {
                save->setEnabled(true);
                title->setEnabled(true);
                rating->setEnabled(true);
                genres->setEnabled(true);
                needsReview->setEnabled(true);
            }
        });
    });
    title->setFocus();
    dialog.exec();
}
