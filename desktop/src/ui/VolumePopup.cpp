#include "VolumePopup.h"

#include "Theme.h"

#include <QAudioOutput>
#include <QFrame>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

QFrame *attachVolumePopup(QToolButton &button, QAudioOutput &audio) {
    auto *popup = new QFrame(&button, Qt::Popup | Qt::FramelessWindowHint);
    popup->setObjectName("volumePopup");
    popup->setStyleSheet(Theme::style(R"(
        QFrame#volumePopup {
            background: ${surfaceRaised};
            border: ${borderWidth}px solid ${borderControl};
        }
    )"));
    auto *layout = new QVBoxLayout(popup);
    const int padding = Theme::metric("spaceSm");
    layout->setContentsMargins(padding, padding, padding, padding);
    auto *slider = new QSlider(Qt::Vertical, popup);
    slider->setAccessibleName(button.accessibleName());
    slider->setFixedHeight(110);
    slider->setRange(0, 100);
    slider->setValue(qRound(audio.volume() * 100));
    layout->addWidget(slider);

    QObject::connect(&button, &QToolButton::clicked, popup, [&button, popup, slider] {
        popup->adjustSize();
        popup->move(button.mapToGlobal(QPoint((button.width() - popup->width()) / 2, -popup->height())));
        popup->setAttribute(Qt::WA_NoMouseReplay);
        popup->show();
        slider->setFocus(Qt::PopupFocusReason);
    });
    QObject::connect(slider, &QSlider::valueChanged, &audio, [&audio](int volume) {
        audio.setVolume(volume / 100.0f);
    });
    return popup;
}
