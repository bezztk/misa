#include "DictationDialog.h"
#include "../api/ApiClient.h"
#include "DialogUtils.h"

#include <QAudioDevice>
#include <QAudioSource>
#include <QDataStream>
#include <QDialogButtonBox>
#include <QLabel>
#include <QMediaDevices>
#include <QNetworkReply>
#include <QProgressBar>
#include <QPushButton>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {
constexpr qsizetype maxPcmBytes = 128 * 1024 * 1024 - 64;

QByteArray wavHeader(const QAudioFormat &format, quint32 bytes) {
    const bool floating = format.sampleFormat() == QAudioFormat::Float;
    const quint16 frameBytes = format.bytesPerFrame();
    QByteArray header;
    QDataStream out(&header, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(bytes + (floating ? 50 : 36) + bytes % 2);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(floating ? 18 : 16) << quint16(floating ? 3 : 1)
        << quint16(format.channelCount()) << quint32(format.sampleRate())
        << quint32(format.sampleRate() * frameBytes) << frameBytes
        << quint16(format.bytesPerSample() * 8);
    if (floating) {
        out << quint16(0);
        out.writeRawData("fact", 4);
        out << quint32(4) << quint32(bytes / frameBytes);
    }
    out.writeRawData("data", 4);
    out << bytes;
    return header;
}
}

DictationDialog::DictationDialog(ApiClient &apiClient, QWidget *parent)
    : QDialog(parent), apiClient(apiClient) {
    setWindowTitle("Diktieren");
    auto *layout = new QVBoxLayout(this);
    auto *recordingRow = new QHBoxLayout;
    recordingIndicator = new QLabel("●", this);
    recordingIndicator->setStyleSheet(Theme::style("color: ${destructiveIcon};"));
    recordingIndicator->hide();
    status = new QLabel(this);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    duration = new QLabel("00:00", this);
    duration->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    duration->setAccessibleName("Aufnahmedauer");
    recordingRow->addWidget(recordingIndicator);
    recordingRow->addWidget(status, 1);
    recordingRow->addWidget(duration);
    layout->addLayout(recordingRow);

    progress = new QProgressBar(this);
    progress->setAccessibleName("Transkription läuft");
    progress->setRange(0, 0);
    progress->hide();
    layout->addWidget(progress);

    auto *buttons = new QDialogButtonBox(this);
    auto *cancel = buttons->addButton("Abbrechen", QDialogButtonBox::RejectRole);
    transcribeButton = buttons->addButton("Transkribieren", QDialogButtonBox::AcceptRole);
    cancel->setAutoDefault(false);
    transcribeButton->setAutoDefault(false);
    transcribeButton->setEnabled(false);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(transcribeButton, &QPushButton::clicked, this, &DictationDialog::transcribe);
    prepareFormDialog(*this, *buttons, 340);

    timer = new QTimer(this);
    timer->setInterval(100);
    connect(timer, &QTimer::timeout, this, &DictationDialog::updateDuration);
}

DictationDialog::~DictationDialog() {
    discardAudio();
}

const QString &DictationDialog::transcript() const {
    return recognizedText;
}

void DictationDialog::showEvent(QShowEvent *event) {
    QDialog::showEvent(event);
    if (!started) {
        started = true;
        startRecording();
    }
}

void DictationDialog::done(int result) {
    discardAudio();
    QDialog::done(result);
}

void DictationDialog::startRecording() {
    const auto device = QMediaDevices::defaultAudioInput();
    if (device.isNull()) {
        showError("Kein Mikrofon verfügbar.");
        return;
    }
    capture = new QAudioSource(device, device.preferredFormat(), this);
    microphone = capture->start();
    if (!microphone || capture->error() != QtAudio::NoError) {
        showError("Das Mikrofon konnte nicht gestartet werden. Prüfe den Mikrofonzugriff.");
        return;
    }
    connect(microphone, &QIODevice::readyRead, this, [this] {
        if (microphone) {
            readAudio();
            if (pcm.size() == maxPcmBytes) {
                showError("Die Aufnahme ist zu groß. Bitte starte ein kürzeres Diktat.");
            }
        }
    }, Qt::QueuedConnection);
    connect(capture, &QAudioSource::stateChanged, this, [this] {
        if (capture && capture->error() != QtAudio::NoError) {
            showError("Die Mikrofonaufnahme wurde unterbrochen.");
        }
    }, Qt::QueuedConnection);

    status->setText("Aufnahme läuft");
    recordingIndicator->show();
    transcribeButton->setEnabled(true);
    timer->start();
}

void DictationDialog::readAudio() {
    pcm.append(microphone->read(std::min<qint64>(microphone->bytesAvailable(), maxPcmBytes - pcm.size())));
}

void DictationDialog::stopRecording() {
    timer->stop();
    if (capture) {
        microphone = nullptr;
        capture->stop();
        capture->deleteLater();
        capture = nullptr;
    }
    recordingIndicator->hide();
    transcribeButton->setEnabled(false);
}

void DictationDialog::updateDuration() {
    const auto elapsed = capture->format().durationForBytes(qint32(pcm.size())) / 1000;
    duration->setText(QTime(0, 0).addMSecs(int(elapsed)).toString(elapsed >= 3600000 ? "hh:mm:ss" : "mm:ss"));
}

void DictationDialog::transcribe() {
    readAudio();
    const auto format = capture->format();
    pcm.chop(pcm.size() % format.bytesPerFrame());
    updateDuration();
    stopRecording();
    if (pcm.isEmpty()) {
        showError("Die Aufnahme enthält keine Audiodaten.");
        return;
    }
    const auto header = wavHeader(format, quint32(pcm.size()));
    if (pcm.size() % 2 != 0) {
        pcm.append('\0');
    }
    pcm.prepend(header);

    status->setText("Aufnahme wird transkribiert …");
    progress->show();
    reply = apiClient.transcribeSpeech(pcm, *this, [this](const QString &text, const QString &error) {
        reply.clear();
        if (!error.isEmpty()) {
            showError(error);
        } else if (text.trimmed().isEmpty()) {
            showError("In der Aufnahme wurde keine Sprache erkannt.");
        } else {
            recognizedText = text;
            accept();
        }
    });
    pcm.clear();
}

void DictationDialog::showError(const QString &message) {
    stopRecording();
    pcm.clear();
    progress->hide();
    status->setText(message);
}

void DictationDialog::discardAudio() {
    stopRecording();
    pcm.clear();
    if (reply) {
        reply->disconnect(this);
        reply->abort();
        reply.clear();
    }
}
