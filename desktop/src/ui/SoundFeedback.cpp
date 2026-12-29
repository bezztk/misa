#include "SoundFeedback.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSoundEffect>
#include <QUrl>

#include <utility>

namespace {
constexpr std::array filenames{
    "deck_ui_navigation.wav",
    "deck_ui_navigation.wav",
    "desktop_toast_default.wav",
    "deck_ui_default_activation.wav",
    "recording_stop.wav",
    "deck_ui_hide_modal.wav",
};
constexpr int achievementGapMs = 160;
}

SoundFeedback &SoundFeedback::instance() {
    static auto *feedback = new SoundFeedback;
    return *feedback;
}

SoundFeedback::SoundFeedback() : QObject(QCoreApplication::instance()) {
    static_assert(filenames.size() == static_cast<std::size_t>(Cue::Count));
    confirmationGap.setSingleShot(true);
    confirmationGap.setTimerType(Qt::PreciseTimer);
    connect(&confirmationGap, &QTimer::timeout, this, &SoundFeedback::playNextConfirmation);

    const QDir soundDirectory(QCoreApplication::applicationDirPath() + "/assets/sounds");
    for (std::size_t index = 0; index < effects.size(); ++index) {
        auto *sound = new QSoundEffect(this);
        effects[index] = sound;
        connect(sound, &QSoundEffect::playingChanged, this, [this, sound] {
            if (sound == confirmation && !sound->isPlaying()) {
                finishConfirmation();
            }
        });
        connect(sound, &QSoundEffect::statusChanged, this, [this] {
            playNextConfirmation();
        });
        const QString path = soundDirectory.filePath(QString::fromLatin1(filenames[index]));
        if (QFileInfo::exists(path)) {
            sound->setSource(QUrl::fromLocalFile(path));
        }
    }
}

QSoundEffect &SoundFeedback::effect(const Cue cue) const {
    return *effects[static_cast<std::size_t>(cue)];
}

void SoundFeedback::play(const Cue cue) {
    if (cue == Cue::DialogSucceeded || cue == Cue::Achievement) {
        confirmations.enqueue({cue, {}});
        playNextConfirmation();
        return;
    }

    auto &sound = effect(cue);
    if (sound.status() == QSoundEffect::Ready) {
        if (interaction) interaction->stop();
        interaction = &sound;
        sound.play();
    }
}

void SoundFeedback::playAchievement(std::function<bool()> showNotification) {
    confirmations.enqueue({Cue::Achievement, std::move(showNotification)});
    playNextConfirmation();
}

void SoundFeedback::playNextConfirmation() {
    if (confirmation || confirmationGap.isActive()) return;

    while (!confirmations.isEmpty()) {
        auto &sound = effect(confirmations.head().cue);
        if (sound.status() == QSoundEffect::Loading) return;

        auto next = confirmations.dequeue();
        if (next.showNotification && !next.showNotification()) continue;
        if (sound.status() != QSoundEffect::Ready) continue;

        if (interaction) interaction->stop();
        confirmation = &sound;
        sound.play();
        if (confirmation == &sound && !sound.isPlaying()) {
            finishConfirmation();
        }
        return;
    }
}

void SoundFeedback::finishConfirmation() {
    const bool afterDialog = confirmation == &effect(Cue::DialogSucceeded);
    confirmation = nullptr;
    // Let the audio backend finish before starting the next effect.
    confirmationGap.start(afterDialog ? achievementGapMs : 0);
}
