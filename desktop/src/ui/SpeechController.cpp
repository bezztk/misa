#include "SpeechController.h"
#include "DialogUtils.h"
#include "SoundFeedback.h"
#include "../api/ApiClient.h"

#include <QApplication>
#include <QAudioDevice>
#include <QAudioSource>
#include <QClipboard>
#include <QDataStream>
#include <QDialogButtonBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMediaDevices>
#include <QMessageBox>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextEdit>
#include <QTime>
#include <QValidator>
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

int editableCursorPosition(QWidget *widget) {
    if (!widget || !widget->isEnabled() || widget->isHidden()) {
        return -1;
    }
    if (auto *input = qobject_cast<QLineEdit *>(widget); input && !input->isReadOnly()) {
        return input->cursorPosition();
    }
    if (auto *input = qobject_cast<QPlainTextEdit *>(widget); input && !input->isReadOnly()) {
        return input->textCursor().position();
    }
    if (auto *input = qobject_cast<QTextEdit *>(widget); input && !input->isReadOnly()) {
        return input->textCursor().position();
    }
    return -1;
}

bool needsSpace(QChar left, QChar right) {
    return !left.isNull() && !right.isNull() && !left.isSpace() && !right.isSpace()
        && !QStringLiteral("([{„«").contains(left)
        && !QStringLiteral(".,;:!?…)]}“»").contains(right);
}

QString spacedText(QString text, QChar left, QChar right) {
    if (needsSpace(left, text.front())) {
        text.prepend(' ');
    }
    if (needsSpace(text.back(), right)) {
        text.append(' ');
    }
    return text;
}

template <typename Editor>
bool insertInDocument(Editor &editor, int position, const QString &text) {
    auto *document = editor.document();
    QTextCursor cursor(document);
    position = std::min(position, document->characterCount() - 1);
    cursor.setPosition(position);
    const QPointer<Editor> input(&editor);
    const auto left = position > 0 ? document->characterAt(position - 1) : QChar{};
    cursor.insertText(spacedText(text, left, document->characterAt(position)));
    if (input) {
        input->setTextCursor(cursor);
    }
    return true;
}

bool insertAt(QWidget *widget, int position, const QString &text) {
    if (editableCursorPosition(widget) < 0) {
        return false;
    }
    if (auto *input = qobject_cast<QLineEdit *>(widget)) {
        const auto current = input->text();
        position = int(std::min<qsizetype>(position, current.size()));
        const auto left = position > 0 ? current.at(position - 1) : QChar{};
        const auto right = position < current.size() ? current.at(position) : QChar{};
        const auto insertion = spacedText(text.simplified(), left, right);
        if (!input->inputMask().isEmpty() || current.size() + insertion.size() > input->maxLength()) {
            return false;
        }
        if (const auto *validator = input->validator()) {
            auto candidate = current;
            candidate.insert(position, insertion);
            int cursor = position + int(insertion.size());
            if (validator->validate(candidate, cursor) != QValidator::Acceptable) {
                return false;
            }
        }
        const QPointer<QLineEdit> field(input);
        input->setCursorPosition(position);
        if (field) {
            field->deselect();
        }
        if (!field) {
            return false;
        }
        field->insert(insertion);
        return true;
    }
    if (auto *input = qobject_cast<QPlainTextEdit *>(widget)) {
        return insertInDocument(*input, position, text);
    }
    return insertInDocument(*qobject_cast<QTextEdit *>(widget), position, text);
}

void restoreFocus(const QPointer<QWidget> &field) {
    if (!field) {
        return;
    }
    QList<QPointer<QWidget>> pages;
    if (!field->isVisible()) {
        for (auto *page = field.data(); page && !page->isWindow(); page = page->parentWidget()) {
            if (qobject_cast<QStackedWidget *>(page->parentWidget())) {
                pages.prepend(page);
            }
        }
    }
    for (const auto &page : pages) {
        if (!page) {
            continue;
        }
        if (auto *stack = qobject_cast<QStackedWidget *>(page->parentWidget())) {
            if (auto *tabs = qobject_cast<QTabWidget *>(stack->parentWidget()); tabs && tabs->indexOf(page) >= 0) {
                tabs->setCurrentWidget(page);
            } else if (stack->indexOf(page) >= 0) {
                stack->setCurrentWidget(page);
            }
        }
    }
    if (field && field->isVisible()) {
        auto *window = field->window();
        if (QApplication::applicationState() == Qt::ApplicationActive && !window->isActiveWindow()) {
            window->activateWindow();
        }
        if (field) {
            field->setFocus(Qt::OtherFocusReason);
        }
    }
}
}

SpeechController::SpeechController(ApiClient &apiClient, QWidget &mainWindow)
    : apiClient(apiClient), mainWindow(mainWindow) {
    qApp->installEventFilter(this);
    timer.setInterval(200);
    connect(&timer, &QTimer::timeout, this, [this] {
        emit recordingDurationChanged(recordingDuration());
    });
}

SpeechController::~SpeechController() {
    stopRecording();
    if (reply) {
        reply->disconnect(this);
        reply->abort();
    }
}

bool SpeechController::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() == QEvent::Hide && target && watched == target.data() && target->isHidden()) {
        target.clear();
    }
    if ((event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)
        && qobject_cast<QWidget *>(watched)) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_M && key->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier)) {
            key->accept();
            if (event->type() == QEvent::KeyPress && !key->isAutoRepeat()) {
                if (currentState == State::Recording) {
                    transcribe();
                } else if (currentState == State::Ready) {
                    startRecording();
                }
            }
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

QString SpeechController::recordingDuration() const {
    const auto ms = elapsed.isValid() ? elapsed.elapsed() : 0;
    return QTime(0, 0).addMSecs(int(ms)).toString(ms >= 3600000 ? "hh:mm:ss" : "mm:ss");
}

void SpeechController::startRecording() {
    if (currentState != State::Ready) {
        return;
    }
    auto *focused = QApplication::focusWidget();
    cursorPosition = editableCursorPosition(focused);
    target = cursorPosition >= 0 ? focused : nullptr;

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
    const QPointer<QAudioSource> source(capture);
    connect(microphone.data(), &QIODevice::readyRead, this, [this, source] {
        if (source && source == capture && microphone) {
            readAudio();
            if (pcm.size() == maxPcmBytes) {
                showError("Die Aufnahme ist zu groß. Bitte starte ein kürzeres Diktat.");
            }
        }
    }, Qt::QueuedConnection);
    connect(capture, &QAudioSource::stateChanged, this, [this, source] {
        if (source && source == capture
            && (source->state() == QtAudio::StoppedState || source->error() != QtAudio::NoError)) {
            showError("Die Mikrofonaufnahme wurde unterbrochen.");
        }
    }, Qt::QueuedConnection);

    elapsed.start();
    timer.start();
    setState(State::Recording);
    SoundFeedback::instance().play(SoundFeedback::Cue::SpeechActivation);
}

void SpeechController::cancelRecording() {
    if (currentState == State::Recording) {
        stopRecording();
        pcm.clear();
        target.clear();
        setState(State::Ready);
        SoundFeedback::instance().play(SoundFeedback::Cue::SpeechCanceled);
    }
}

void SpeechController::readAudio() {
    pcm.append(microphone->read(std::min<qint64>(microphone->bytesAvailable(), maxPcmBytes - pcm.size())));
}

void SpeechController::stopRecording() {
    timer.stop();
    if (capture) {
        auto *source = capture;
        capture = nullptr;
        microphone.clear();
        source->stop();
        source->deleteLater();
    }
}

void SpeechController::transcribe() {
    if (currentState != State::Recording) {
        return;
    }
    if (!microphone || capture->state() == QtAudio::StoppedState || capture->error() != QtAudio::NoError) {
        showError("Die Mikrofonaufnahme wurde unterbrochen.");
        return;
    }
    readAudio();
    if (pcm.size() == maxPcmBytes) {
        showError("Die Aufnahme ist zu groß. Bitte starte ein kürzeres Diktat.");
        return;
    }
    const auto format = capture->format();
    pcm.chop(pcm.size() % format.bytesPerFrame());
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

    setState(State::Transcribing);
    SoundFeedback::instance().play(SoundFeedback::Cue::SpeechActivation);
    reply = apiClient.transcribeSpeech(pcm, *this, [this](const QString &text, const QString &error) {
        reply.clear();
        if (!error.isEmpty()) {
            showError(error);
        } else if (text.trimmed().isEmpty()) {
            showError("In der Aufnahme wurde keine Sprache erkannt.");
        } else {
            const auto field = target;
            const int position = cursorPosition;
            target.clear();
            setState(State::Ready);
            if (insertAt(field, position, text.trimmed())) {
                restoreFocus(field);
            } else {
                showTranscript(text);
            }
        }
    });
    pcm.clear();
}

void SpeechController::setState(State state) {
    if (currentState != state) {
        currentState = state;
        emit stateChanged(state);
    }
}

QWidget *SpeechController::dialogParent() const {
    if (auto *window = QApplication::activeWindow()) {
        return window;
    }
    return &mainWindow;
}

void SpeechController::showError(const QString &message) {
    stopRecording();
    pcm.clear();
    target.clear();
    setState(State::Ready);

    auto *dialog = new QMessageBox(QMessageBox::Warning, "Diktieren", message, QMessageBox::Ok, dialogParent());
    dialog->setTextFormat(Qt::PlainText);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}

void SpeechController::showTranscript(const QString &text) {
    auto *dialog = new QDialog(dialogParent());
    dialog->setWindowTitle("Transkription");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QVBoxLayout(dialog);
    auto *input = new QPlainTextEdit(text, dialog);
    input->setAccessibleName("Transkribierter Text");
    input->setMaximumHeight(160);
    layout->addWidget(input);
    auto *buttons = new QDialogButtonBox(dialog);
    auto *copy = buttons->addButton("Kopieren", QDialogButtonBox::ActionRole);
    buttons->addButton("Schließen", QDialogButtonBox::RejectRole);
    connect(copy, &QPushButton::clicked, dialog, [input] {
        QApplication::clipboard()->setText(input->toPlainText());
    });
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    prepareFormDialog(*dialog, *buttons, 380);
    input->setFocus();
    dialog->open();
}
