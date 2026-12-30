#include "ChromeBar.h"
#include "SpeechController.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QProgressBar>
#include <QStyle>
#include <QToolButton>

#ifdef Q_OS_WIN
#include <QtCore/qt_windows.h>
#include <windowsx.h>
#endif

namespace {
QIcon restoreWindowIcon(QWidget *widget) {
    QPixmap pixmap = widget->style()->standardIcon(QStyle::SP_TitleBarNormalButton)
        .pixmap(Theme::iconSize("iconSmall"), 2.0);
    QPainter painter(&pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(QRectF(QPointF(), pixmap.deviceIndependentSize()), Theme::color("textPrimary"));
    painter.end();
    return QIcon(pixmap);
}

#ifdef Q_OS_WIN
POINT clientPoint(const MSG &message) {
    POINT point{GET_X_LPARAM(message.lParam), GET_Y_LPARAM(message.lParam)};
    ScreenToClient(message.hwnd, &point);
    return point;
}
#endif
}

ChromeBar::ChromeBar(QWidget *window, const bool showWindowTitle) : QWidget(window) {
    setObjectName("chromeBar");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(Theme::style(Theme::chromeBar));

    const int height = Theme::metric("chromeBarHeight");
    const int border = Theme::metric("borderWidth");
    setFixedHeight(height + border);
    barLayout = new QHBoxLayout(this);
    barLayout->setContentsMargins(0, 0, 0, border);
    barLayout->setSpacing(0);

    appIcon = new QLabel(this);
    appIcon->setAlignment(Qt::AlignCenter);
    appIcon->setFixedSize(height, height);
    barLayout->addWidget(appIcon);
    updateWindowIcon();

    dragArea = new QWidget(this);
    barLayout->addWidget(dragArea, 1);
    if (showWindowTitle) {
        auto *title = new QLabel(window->windowTitle(), dragArea);
        title->setTextFormat(Qt::PlainText);
        title->setAttribute(Qt::WA_TransparentForMouseEvents);
        title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        auto *titleLayout = new QHBoxLayout(dragArea);
        titleLayout->setContentsMargins(0, 0, Theme::metric("spaceSm"), 0);
        titleLayout->addWidget(title);
        connect(window, &QWidget::windowTitleChanged, title, &QLabel::setText);
    }

    auto *minimizeButton = createWindowButton("Minimieren");
    minimizeButton->setIcon(Icons::get(Icons::Minimize));
    connect(minimizeButton, &QToolButton::clicked, window, &QWidget::showMinimized);

    maximizeButton = createWindowButton("Maximieren");
    updateMaximizeButton();
    connect(maximizeButton, &QToolButton::clicked, window, [window] {
        if (window->isMaximized()) {
            window->showNormal();
        } else {
            window->showMaximized();
        }
    });

    auto *closeButton = createWindowButton("Schließen");
    closeButton->setObjectName("chromeCloseButton");
    closeButton->setIcon(Icons::get(Icons::Close));
    connect(closeButton, &QToolButton::clicked, window, &QWidget::close);

    window->installEventFilter(this);
}

void ChromeBar::addControl(QWidget *control) {
    barLayout->insertWidget(barLayout->indexOf(dragArea), control);
}

QToolButton *ChromeBar::addSettingsButton() {
    auto *button = new QToolButton(this);
    const int size = Theme::metric("chromeBarHeight");
    button->setFixedSize(size, size);
    button->setIcon(Icons::get(Icons::Settings));
    button->setIconSize(Theme::iconSize("iconStandard"));
    button->setAccessibleName("Einstellungen");
    button->setToolTip("Einstellungen");
    button->setFocusPolicy(Qt::TabFocus);

    const int position = barLayout->indexOf(dragArea) + 1;
    barLayout->insertWidget(position, button);
    barLayout->insertSpacing(position + 1, Theme::metric("spaceSm"));
    return button;
}

void ChromeBar::addSpeechControls(SpeechController &speech) {
    auto *controls = new QWidget(this);
    auto *layout = new QHBoxLayout(controls);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    const int size = Theme::metric("chromeBarHeight");
    const auto addButton = [controls, layout, size](const Icons::Resource &icon, const QString &label) {
        auto *button = new QToolButton(controls);
        button->setFixedSize(size, size);
        button->setIcon(Icons::get(icon));
        button->setIconSize(Theme::iconSize("iconStandard"));
        button->setAccessibleName(label);
        button->setToolTip(label);
        // A mouse click must leave the active editor focused until recording starts.
        button->setFocusPolicy(Qt::TabFocus);
        layout->addWidget(button);
        return button;
    };

    auto *start = addButton(Icons::Dictate, "Diktieren (Ctrl + Shift + M)");
    auto *duration = new QLabel(controls);
    duration->setStyleSheet(Theme::style("color: ${destructiveIcon}; padding: 0 ${spaceSm}px;"));
    duration->setAccessibleName("Aufnahmedauer");
    layout->addWidget(duration);
    auto *cancel = addButton(Icons::StopRecording, "Aufnahme verwerfen");
    auto *send = addButton(Icons::Send, "Aufnahme transkribieren (Ctrl + Shift + M)");

    auto *status = new QLabel("Wird transkribiert …", controls);
    status->setStyleSheet(Theme::style("color: ${textSecondary}; padding: 0 ${spaceSm}px;"));
    layout->addWidget(status);
    auto *progress = new QProgressBar(controls);
    progress->setRange(0, 0);
    progress->setTextVisible(false);
    progress->setFixedSize(32, 4);
    layout->addWidget(progress);

    connect(start, &QToolButton::clicked, &speech, &SpeechController::startRecording);
    connect(cancel, &QToolButton::clicked, &speech, &SpeechController::cancelRecording);
    connect(send, &QToolButton::clicked, &speech, &SpeechController::transcribe);

    const auto updateDuration = [duration](const QString &text) { duration->setText("●  " + text); };
    const auto updateState = [start, duration, cancel, send, status, progress, updateDuration, &speech](
        const SpeechController::State state) {
        const bool recording = state == SpeechController::State::Recording;
        const bool transcribing = state == SpeechController::State::Transcribing;
        if (recording) {
            updateDuration(speech.recordingDuration());
        }
        const bool moveFocus = start->hasFocus() || cancel->hasFocus() || send->hasFocus();
        start->setVisible(state == SpeechController::State::Ready);
        duration->setVisible(recording);
        cancel->setVisible(recording);
        send->setVisible(recording);
        status->setVisible(transcribing);
        progress->setVisible(transcribing);
        if (moveFocus && !transcribing) {
            (recording ? send : start)->setFocus(Qt::OtherFocusReason);
        }
    };
    connect(&speech, &SpeechController::stateChanged, controls, updateState);
    connect(&speech, &SpeechController::recordingDurationChanged, duration, updateDuration);
    updateState(speech.state());
    addControl(controls);
}

QToolButton *ChromeBar::createWindowButton(const QString &label) {
    auto *button = new QToolButton(this);
    button->setFixedSize(Theme::metric("chromeWindowButtonWidth"), Theme::metric("chromeBarHeight"));
    button->setIconSize(Theme::iconSize("iconSmall"));
    button->setAccessibleName(label);
    button->setToolTip(label);
    button->setFocusPolicy(Qt::TabFocus);
    barLayout->addWidget(button);
    return button;
}

void ChromeBar::updateWindowIcon() {
    appIcon->setPixmap(window()->windowIcon().pixmap(Theme::iconSize("iconAction"), devicePixelRatioF()));
}

void ChromeBar::updateMaximizeButton() {
    const bool maximized = window()->isMaximized();
    const QString label = maximized ? "Wiederherstellen" : "Maximieren";
    maximizeButton->setIcon(maximized ? restoreWindowIcon(this) : Icons::get(Icons::Maximize));
    maximizeButton->setAccessibleName(label);
    maximizeButton->setToolTip(label);
}

bool ChromeBar::eventFilter(QObject *watched, QEvent *event) {
    switch (event->type()) {
        case QEvent::WindowIconChange:
        case QEvent::DevicePixelRatioChange:
            updateWindowIcon();
            break;
        case QEvent::WindowStateChange:
            updateMaximizeButton();
            break;
#ifdef Q_OS_WIN
        case QEvent::Show:
            // Recalculate the native frame before the window is first displayed.
            SetWindowPos(reinterpret_cast<HWND>(window()->winId()), nullptr, 0, 0, 0, 0,
                         SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            break;
#endif
        default:
            break;
    }
    return QWidget::eventFilter(watched, event);
}

#ifdef Q_OS_WIN
bool ChromeBar::handleNativeEvent(void *message, qintptr *result) {
    const auto &msg = *static_cast<const MSG *>(message);
    switch (msg.message) {
        case WM_NCCALCSIZE: {
            if (!msg.wParam) {
                return false;
            }
            auto &client = reinterpret_cast<NCCALCSIZE_PARAMS *>(msg.lParam)->rgrc[0];
            const RECT frame = client;
            DefWindowProcW(msg.hwnd, msg.message, msg.wParam, msg.lParam);
            // Keep the side and bottom frame and reserve the top resize border only when maximized.
            client.top = frame.top + (IsZoomed(msg.hwnd) ? frame.bottom - client.bottom : 0);
            *result = 0;
            return true;
        }
        case WM_NCACTIVATE:
            *result = DefWindowProcW(msg.hwnd, msg.message, msg.wParam, -1);
            return true;
        case WM_NCHITTEST: {
            const POINT point = clientPoint(msg);
            RECT client{};
            GetClientRect(msg.hwnd, &client);
            if (!PtInRect(&client, point)) {
                return false;
            }

            if (!IsZoomed(msg.hwnd)) {
                const UINT dpi = GetDpiForWindow(msg.hwnd);
                const int border = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi)
                    + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                if (point.y < border) {
                    *result = HTTOP;
                    if (point.x < border) {
                        *result = HTTOPLEFT;
                    } else if (point.x >= client.right - border) {
                        *result = HTTOPRIGHT;
                    }
                    return true;
                }
            }

            const qreal scale = window()->devicePixelRatioF();
            const QPointF position = mapFrom(window(), QPointF(point.x / scale, point.y / scale));
            const QWidget *control = childAt(position);
            *result = HTCLIENT;
            if (control == maximizeButton) {
                *result = HTMAXBUTTON;
            } else if (control == appIcon) {
                *result = HTSYSMENU;
            } else if (control == dragArea) {
                *result = HTCAPTION;
            }
            return true;
        }
        case WM_NCMOUSEMOVE:
        case WM_NCMOUSELEAVE: {
            const bool hovered = msg.message == WM_NCMOUSEMOVE && msg.wParam == HTMAXBUTTON;
            if (hovered != maximizeButton->underMouse()) {
                maximizeButton->setAttribute(Qt::WA_UnderMouse, hovered);
                maximizeButton->update();
                if (hovered) {
                    TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT), TME_NONCLIENT | TME_LEAVE, msg.hwnd, 0};
                    TrackMouseEvent(&tracking);
                }
            }
            return false;
        }
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
            if (msg.wParam == HTMAXBUTTON) {
                // Deliver the press to the Qt button. Qt captures the mouse until release.
                const POINT point = clientPoint(msg);
                SendMessageW(msg.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(point.x, point.y));
                *result = 0;
                return true;
            }
            return false;
        default:
            return false;
    }
}
#endif
