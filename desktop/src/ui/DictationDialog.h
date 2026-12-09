#ifndef DESKTOP_DICTATIONDIALOG_H
#define DESKTOP_DICTATIONDIALOG_H

#include <QDialog>
#include <QPointer>

class ApiClient;
class QAudioSource;
class QIODevice;
class QLabel;
class QNetworkReply;
class QProgressBar;
class QPushButton;
class QShowEvent;
class QTimer;

class DictationDialog : public QDialog {
public:
    explicit DictationDialog(ApiClient &apiClient, QWidget *parent = nullptr);
    ~DictationDialog() override;

    const QString &transcript() const;

protected:
    void showEvent(QShowEvent *event) override;
    void done(int result) override;

private:
    void startRecording();
    void readAudio();
    void stopRecording();
    void updateDuration();
    void transcribe();
    void showError(const QString &message);
    void discardAudio();

    ApiClient &apiClient;
    QAudioSource *capture = nullptr;
    QIODevice *microphone = nullptr;
    QByteArray pcm;
    QPointer<QNetworkReply> reply;
    QString recognizedText;
    bool started = false;
    QLabel *recordingIndicator;
    QLabel *status;
    QLabel *duration;
    QProgressBar *progress;
    QPushButton *transcribeButton;
    QTimer *timer;
};

#endif // DESKTOP_DICTATIONDIALOG_H
