#include "MusicView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "Theme.h"
#include "TrackEditDialog.h"
#include "resources/Icons.h"

#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkReply>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace {
QString formatPlaybackTime(const qint64 milliseconds) {
    const qint64 seconds = milliseconds / 1000;
    return QString("%1:%2").arg(seconds / 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
}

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
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(list, 1);
    layout->addWidget(createPlayerBar());

    player.setAudioOutput(&audioOutput);
    connect(&player, &QMediaPlayer::playingChanged, this, &MusicView::updatePlayerControls);
    connect(&player, &QMediaPlayer::positionChanged, this, &MusicView::updateTimeline);
    connect(&player, &QMediaPlayer::durationChanged, this, &MusicView::updateTimeline);
    connect(&player, &QMediaPlayer::seekableChanged, this, &MusicView::updateTimeline);
    connect(&player, &QMediaPlayer::errorOccurred, this, [this] {
        if (audioBuffer.isOpen()) {
            trackTitle->setText("Titel konnte nicht abgespielt werden.");
        }
    });
    connect(&player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia) {
            const quint64 revision = audioRevision;
            QTimer::singleShot(0, this, [this, revision] {
                if (revision == audioRevision && player.mediaStatus() == QMediaPlayer::EndOfMedia) {
                    playAdjacentTrack(1);
                }
            });
        }
    });
    connect(list, &QListWidget::itemActivated, this, [this](const QListWidgetItem *item) {
        playTrack(*item);
    });
    connect(list, &QListWidget::customContextMenuRequested, this, &MusicView::showTrackMenu);

    connect(&apiClient, &ApiClient::musicChanged, this, &MusicView::refresh);
    updatePlayerControls();
    updateTimeline();
}

QWidget *MusicView::createPlayerBar() {
    auto *bar = new QWidget(this);
    auto *layout = new QVBoxLayout(bar);
    const int margin = Theme::metric("spaceLg");
    layout->setContentsMargins(margin, Theme::metric("spaceSm"), margin, Theme::metric("spaceSm"));
    layout->setSpacing(Theme::metric("spaceXs"));

    auto *timeline = new QHBoxLayout;
    positionSlider = new QSlider(Qt::Horizontal, bar);
    positionSlider->setAccessibleName("Wiedergabeposition");
    positionSlider->setRange(0, 0);
    positionSlider->setTracking(false);
    timeline->addWidget(positionSlider, 1);
    trackTime = new QLabel(bar);
    trackTime->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto timeFont = trackTime->font();
    timeFont.setPixelSize(Theme::metric("fontCaption"));
    trackTime->setFont(timeFont);
    timeline->addWidget(trackTime);
    layout->addLayout(timeline);

    auto *controls = new QGridLayout;
    auto *transport = new QWidget(bar);
    auto *buttons = new QHBoxLayout(transport);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(Theme::metric("spaceXs"));
    const auto addButton = [transport, buttons](QStyle::StandardPixmap icon, const QString &label) {
        auto *button = new QToolButton(transport);
        button->setIcon(button->style()->standardIcon(icon));
        button->setAccessibleName(label);
        button->setToolTip(label);
        buttons->addWidget(button);
        return button;
    };
    previousButton = addButton(QStyle::SP_MediaSkipBackward, "Vorheriger Titel");
    playButton = addButton(QStyle::SP_MediaPlay, "Abspielen");
    nextButton = addButton(QStyle::SP_MediaSkipForward, "Nächster Titel");
    controls->addWidget(transport, 0, 0);

    trackTitle = new QLabel(bar);
    trackTitle->setTextFormat(Qt::PlainText);
    trackTitle->setAlignment(Qt::AlignCenter);
    trackTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    controls->addWidget(trackTitle, 0, 1);
    controls->setColumnStretch(1, 1);
    controls->setColumnMinimumWidth(2, transport->sizeHint().width());
    layout->addLayout(controls);

    connect(previousButton, &QToolButton::clicked, this, [this] { playAdjacentTrack(-1); });
    connect(playButton, &QToolButton::clicked, this, &MusicView::togglePlayback);
    connect(nextButton, &QToolButton::clicked, this, [this] { playAdjacentTrack(1); });
    connect(positionSlider, &QSlider::sliderMoved, this, [this](const int seconds) {
        showTime(qint64(seconds) * 1000);
    });
    connect(positionSlider, &QSlider::valueChanged, this, [this](const int seconds) {
        player.setPosition(qint64(seconds) * 1000);
    });
    return bar;
}

void MusicView::playTrack(const QListWidgetItem &item) {
    clearPlayback();
    const quint64 revision = audioRevision;

    currentTrackId = item.data(Qt::UserRole).toInt();
    list->setCurrentRow(list->row(&item));
    trackTitle->setText(item.text());
    trackTitle->setToolTip(item.text());
    audioRequest = apiClient.getTrackAudio(currentTrackId, *this, [this, revision](QByteArray bytes) {
        if (revision != audioRevision) {
            return;
        }
        audioRequest.clear();
        if (bytes.isEmpty()) {
            trackTitle->setText("Titel konnte nicht geladen werden.");
        } else {
            audioBuffer.buffer() = std::move(bytes);
            audioBuffer.open(QIODevice::ReadOnly);
            player.setSourceDevice(&audioBuffer, QUrl("track.m4a"));
            player.play();
        }
        updatePlayerControls();
    });
    updatePlayerControls();
    updateTimeline();
}

void MusicView::clearPlayback() {
    ++audioRevision;
    if (auto *reply = audioRequest.data()) {
        audioRequest.clear();
        reply->abort();
    }
    currentTrackId = 0;
    player.setSource({});
    audioBuffer.close();
    audioBuffer.buffer().clear();
    trackTitle->clear();
    trackTitle->setToolTip({});
    updatePlayerControls();
    updateTimeline();
}

void MusicView::showTrackMenu(const QPoint &position) {
    const auto *item = list->itemAt(position);
    if (!item) {
        return;
    }
    const int id = item->data(Qt::UserRole).toInt();
    const QString title = item->text();
    QMenu menu(this);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten …");
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen …");
    const auto *action = menu.exec(list->viewport()->mapToGlobal(position));
    if (action == edit) {
        apiClient.getTrackDetails(id, *this, [this, id](const TrackEditDetails &details) {
            showTrackEditDialog(window(), apiClient, id, details);
        });
    } else if (action == remove) {
        QMessageBox confirm(QMessageBox::Question, "Track löschen",
            QString("„%1“ und die zugehörige Audiodatei löschen?").arg(title),
            QMessageBox::Yes | QMessageBox::No, window());
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::No);
        if (confirm.exec() == QMessageBox::Yes) {
            apiClient.deleteTrack(id, [view = QPointer(this), id](const bool deleted) {
                if (view && deleted && view->currentTrackId == id) {
                    view->clearPlayback();
                }
            });
        }
    }
}

void MusicView::togglePlayback() {
    if (player.isPlaying()) {
        player.pause();
    } else if (audioBuffer.isOpen() && player.error() == QMediaPlayer::NoError) {
        player.play();
    } else if (const auto *item = list->currentItem() ? list->currentItem() : list->item(0)) {
        playTrack(*item);
    }
}

void MusicView::playAdjacentTrack(const int offset) {
    const int row = currentTrackRow();
    if (row >= 0) {
        if (const auto *item = list->item(row + offset)) {
            playTrack(*item);
        }
    }
}

int MusicView::currentTrackRow() const {
    for (int row = 0; row < list->count(); ++row) {
        if (list->item(row)->data(Qt::UserRole).toInt() == currentTrackId) {
            return row;
        }
    }
    return -1;
}

void MusicView::updatePlayerControls() {
    const int row = currentTrackRow();
    previousButton->setEnabled(row > 0);
    nextButton->setEnabled(row >= 0 && row + 1 < list->count());
    playButton->setEnabled(!audioRequest && (list->count() > 0 || audioBuffer.isOpen()));
    const bool playing = player.isPlaying();
    const QString label = playing ? "Pausieren" : "Abspielen";
    playButton->setIcon(playButton->style()->standardIcon(playing ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
    playButton->setAccessibleName(label);
    playButton->setToolTip(label);
}

void MusicView::updateTimeline() {
    const QSignalBlocker blocker(positionSlider);
    positionSlider->setMaximum(static_cast<int>(player.duration() / 1000));
    positionSlider->setEnabled(player.isSeekable() && player.duration() > 0);
    if (!positionSlider->isSliderDown()) {
        positionSlider->setValue(static_cast<int>(player.position() / 1000));
        showTime(player.position());
    }
}

void MusicView::showTime(const qint64 position) {
    trackTime->setText(formatPlaybackTime(position) + " / " + formatPlaybackTime(player.duration()));
}

void MusicView::refresh() {
    const quint64 revision = ++loadRevision;
    apiClient.getMusicTracks(*this, [this, revision](const std::vector<TrackListItem> &tracks) {
        if (revision != loadRevision) {
            return;
        }
        const auto *selected = list->currentItem();
        const int selectedId = selected ? selected->data(Qt::UserRole).toInt() : currentTrackId;
        list->clear();
        for (const auto &track : tracks) {
            auto *item = new QListWidgetItem(track.title, list);
            item->setData(Qt::UserRole, track.id);
            if (track.id == selectedId) {
                list->setCurrentItem(item);
            }
            if (track.id == currentTrackId && (audioRequest || player.error() == QMediaPlayer::NoError)) {
                trackTitle->setText(track.title);
                trackTitle->setToolTip(track.title);
            }
        }
        updatePlayerControls();
    });
}

void MusicView::openImportDialog() {
    MusicImportDialog dialog(apiClient, window());
    dialog.exec();
}
