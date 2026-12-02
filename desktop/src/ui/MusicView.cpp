#include "MusicView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "Theme.h"

#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

namespace {
class MusicImportDialog final : public QDialog {
public:
    explicit MusicImportDialog(ApiClient &apiClient, QWidget *parent)
        : QDialog(parent), apiClient(apiClient) {
        setWindowTitle("Titel importieren");
        setWindowModality(Qt::ApplicationModal);
        auto *form = new QFormLayout(this);

        urlField = new QLineEdit(this);
        urlField->setPlaceholderText("https://www.youtube.com/…");
        urlField->setClearButtonEnabled(true);
        form->addRow("&YouTube-Link", urlField);

        activity = new QWidget(this);
        auto *activityLayout = new QHBoxLayout(activity);
        activityLayout->setContentsMargins(0, 0, 0, 0);
        auto *slider = new QSlider(Qt::Horizontal, activity);
        slider->setRange(0, 100);
        slider->setFocusPolicy(Qt::NoFocus);
        slider->setAttribute(Qt::WA_TransparentForMouseEvents);
        slider->setAccessibleName("Download läuft");
        activityLayout->addWidget(slider, 1);
        elapsedLabel = new QLabel(activity);
        activityLayout->addWidget(elapsedLabel);
        activity->hide();
        form->addRow(activity);

        animation = new QPropertyAnimation(slider, "value", this);
        animation->setDuration(1800);
        animation->setLoopCount(-1);
        animation->setKeyValueAt(0.0, slider->minimum());
        animation->setKeyValueAt(0.5, slider->maximum());
        animation->setKeyValueAt(1.0, slider->minimum());
        connect(&timer, &QTimer::timeout, this, &MusicImportDialog::updateElapsed);

        errorLabel = new QLabel(this);
        errorLabel->setWordWrap(true);
        errorLabel->hide();
        form->addRow(errorLabel);

        auto *buttons = new QDialogButtonBox(this);
        cancelButton = buttons->addButton("Abbrechen", QDialogButtonBox::RejectRole);
        cancelButton->setAutoDefault(false);
        importButton = buttons->addButton("Importieren", QDialogButtonBox::AcceptRole);
        importButton->setAutoDefault(false);
        connect(cancelButton, &QPushButton::clicked, this, &MusicImportDialog::reject);
        connect(importButton, &QPushButton::clicked, this, &MusicImportDialog::startImport);
        connect(urlField, &QLineEdit::returnPressed, this, &MusicImportDialog::startImport);
        connect(urlField, &QLineEdit::textChanged, this, &MusicImportDialog::updateControls);

        prepareFormDialog(*this, *buttons);
        updateControls();
        urlField->setFocus();
    }

    void reject() override {
        if (!importing) {
            QDialog::reject();
        }
    }

protected:
    void closeEvent(QCloseEvent *event) override {
        if (importing) {
            event->ignore();
            return;
        }
        QDialog::closeEvent(event);
    }

private:
    void startImport() {
        const QString url = urlField->text().trimmed();
        if (importing || url.isEmpty()) {
            return;
        }

        importing = true;
        updateControls();
        errorLabel->hide();
        stopwatch.start();
        updateElapsed();
        activity->show();
        animation->start();
        timer.start(1000);

        apiClient.importMusic(url, *this, [this](const QString &error) {
            timer.stop();
            animation->stop();
            importing = false;
            if (error.isEmpty()) {
                accept();
                return;
            }
            activity->hide();
            errorLabel->setText(error);
            errorLabel->show();
            updateControls();
            urlField->setFocus();
        });
    }

    void updateElapsed() {
        elapsedLabel->setText(QString("%1 s").arg(stopwatch.elapsed() / 1000));
    }

    void updateControls() {
        urlField->setEnabled(!importing);
        cancelButton->setEnabled(!importing);
        importButton->setEnabled(!importing && !urlField->text().trimmed().isEmpty());
    }

    ApiClient &apiClient;
    QLineEdit *urlField;
    QWidget *activity;
    QLabel *elapsedLabel;
    QLabel *errorLabel;
    QPushButton *cancelButton;
    QPushButton *importButton;
    QPropertyAnimation *animation;
    QTimer timer;
    QElapsedTimer stopwatch;
    bool importing = false;
};
}

MusicView::MusicView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient), list(new QListWidget(this)) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setAccessibleName("Musiktitel");
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    layout->addWidget(list);

    connect(&apiClient, &ApiClient::musicChanged, this, &MusicView::refresh);
}

void MusicView::refresh() {
    const quint64 revision = ++loadRevision;
    apiClient.getMusicTitles(*this, [this, revision](const QStringList &titles) {
        if (revision == loadRevision) {
            list->clear();
            list->addItems(titles);
        }
    });
}

void MusicView::openImportDialog() {
    MusicImportDialog dialog(apiClient, window());
    dialog.exec();
}
