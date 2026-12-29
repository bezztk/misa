#ifndef DESKTOP_SOUNDFEEDBACK_H
#define DESKTOP_SOUNDFEEDBACK_H

#include <QObject>
#include <QQueue>
#include <QTimer>

#include <array>
#include <cstddef>
#include <functional>

class QSoundEffect;

class SoundFeedback final : public QObject {
public:
    enum class Cue {
        Navigation,
        DialogSucceeded,
        Achievement,
        SpeechActivation,
        SpeechCanceled,
        TabClosed,
        Count,
    };

    static SoundFeedback &instance();
    void play(Cue cue);
    void playAchievement(std::function<bool()> showNotification);

private:
    struct Confirmation {
        Cue cue;
        std::function<bool()> showNotification;
    };

    SoundFeedback();
    QSoundEffect &effect(Cue cue) const;
    void playNextConfirmation();
    void finishConfirmation();

    std::array<QSoundEffect *, static_cast<std::size_t>(Cue::Count)> effects;
    QQueue<Confirmation> confirmations;
    QTimer confirmationGap;
    QSoundEffect *interaction = nullptr;
    QSoundEffect *confirmation = nullptr;
};

#endif // DESKTOP_SOUNDFEEDBACK_H
