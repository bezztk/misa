#ifndef DESKTOP_SPEECHCONTROLLER_H
#define DESKTOP_SPEECHCONTROLLER_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>

class ApiClient;
class QAudioSource;
class QIODevice;
class QNetworkReply;
class QWidget;

class SpeechController final : public QObject {
    Q_OBJECT

public:
    enum class State { Ready, Recording, Transcribing };

    SpeechController(ApiClient &apiClient, QWidget &mainWindow);
    ~SpeechController() override;

    State state() const { return currentState; }
    QString recordingDuration() const;
    void startRecording();
    void cancelRecording();
    void transcribe();

signals:
    void stateChanged(State state);
    void recordingDurationChanged(const QString &duration);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setState(State state);
    void readAudio();
    void stopRecording();
    void showError(const QString &message);
    void showTranscript(const QString &text);
    QWidget *dialogParent() const;

    ApiClient &apiClient;
    QWidget &mainWindow;
    State currentState = State::Ready;
    QAudioSource *capture = nullptr;
    QPointer<QIODevice> microphone;
    QByteArray pcm;
    QPointer<QNetworkReply> reply;
    QPointer<QWidget> target;
    int cursorPosition = 0;
    QTimer timer;
    QElapsedTimer elapsed;
};

#endif // DESKTOP_SPEECHCONTROLLER_H
