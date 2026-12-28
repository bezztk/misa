#include "StartupView.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QUrl>

#include <algorithm>

namespace {
constexpr std::array<qint64, StartupView::stepCount> rowStarts{
    2300, 2520, 2760, 2950, 3110, 3230, 3350, 3460, 3570
};
constexpr qint64 quoteStart = 5480;
constexpr qint64 transitionStart = 9200;
constexpr qint64 introEnd = 10031;
constexpr qint64 lateTransitionDuration = 320;

qreal eased(qint64 position, qint64 start, qint64 end) {
    static const QEasingCurve curve(QEasingCurve::InOutCubic);
    const qreal fraction = std::clamp<qreal>(static_cast<qreal>(position - start) / (end - start), 0.0, 1.0);
    return curve.valueForProgress(fraction);
}

void setLabelStyle(QLabel &label, const char *fontSize, QFont::Weight weight = QFont::Normal) {
    auto font = label.font();
    font.setPixelSize(Theme::metric(fontSize));
    font.setWeight(weight);
    label.setFont(font);
    label.setTextFormat(Qt::PlainText);
}

void setLabelColor(QLabel &label, const QColor &color) {
    auto palette = label.palette();
    palette.setColor(QPalette::WindowText, color);
    label.setPalette(palette);
}

void addOpacityEffect(QWidget &widget) {
    auto *effect = new QGraphicsOpacityEffect(&widget);
    effect->setOpacity(0.0);
    widget.setGraphicsEffect(effect);
}

void place(QWidget &widget, const QRect &geometry, qreal opacity) {
    widget.setGeometry(geometry);
    static_cast<QGraphicsOpacityEffect *>(widget.graphicsEffect())->setOpacity(opacity);
    widget.setVisible(opacity > 0.0);
}
}

StartupView::StartupView(const std::array<QString, stepCount> &stepNames, QWidget *parent)
    : QWidget(parent), logo(new QWidget(this)), quote(new QLabel(this)), author(new QLabel(this)),
      retryButton(new QPushButton("Erneut versuchen", this)), skipShortcut(new QShortcut(this)) {
    const int gap = Theme::metric("spaceMd");
    auto *logoLayout = new QHBoxLayout(logo);
    logoLayout->setContentsMargins(0, 0, 0, 0);
    logoLayout->setSpacing(gap);
    auto *icon = new QLabel(logo);
    const int iconSize = 2 * Theme::metric("spaceXl");
    icon->setPixmap(Icons::get(Icons::Misa).pixmap(QSize(iconSize, iconSize), devicePixelRatioF()));
    logoLayout->addWidget(icon);
    auto *wordmark = new QLabel("Misa", logo);
    setLabelStyle(*wordmark, "fontDisplay", QFont::DemiBold);
    logoLayout->addWidget(wordmark);
    addOpacityEffect(*logo);

    for (int i = 0; i < stepCount; ++i) {
        auto &row = rows[i];
        row.widget = new QWidget(this);
        auto *layout = new QHBoxLayout(row.widget);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(gap);
        row.name = new QLabel(stepNames[i], row.widget);
        setLabelStyle(*row.name, "fontBody");
        layout->addWidget(row.name, 1);
        row.progress = new QProgressBar(row.widget);
        row.progress->setAccessibleName(stepNames[i]);
        row.progress->setTextVisible(false);
        row.progress->setFixedSize(3 * Theme::metric("spaceXl"), Theme::metric("spaceXs"));
        layout->addWidget(row.progress);
        row.status = new QLabel(row.widget);
        setLabelStyle(*row.status, "fontCaption");
        row.status->setFixedWidth(row.status->fontMetrics().horizontalAdvance("Warte auf Server") + gap);
        layout->addWidget(row.status);
        addOpacityEffect(*row.widget);
    }

    setLabelStyle(*quote, "fontDocumentTitle", QFont::DemiBold);
    quote->setWordWrap(true);
    quote->setAlignment(Qt::AlignCenter);
    addOpacityEffect(*quote);
    setLabelStyle(*author, "fontTitle");
    setLabelColor(*author, Theme::color("textSecondary"));
    author->setAlignment(Qt::AlignCenter);
    addOpacityEffect(*author);

    retryButton->setProperty("formAction", true);
    setStyleSheet(Theme::style(Theme::formDialog));
    addOpacityEffect(*retryButton);
    connect(retryButton, &QPushButton::clicked, this, &StartupView::retryRequested);
    skipShortcut->setKeys({QKeySequence(Qt::Key_Space), QKeySequence(Qt::Key_Escape)});
    skipShortcut->setAutoRepeat(false);
    connect(skipShortcut, &QShortcut::activated, this, &StartupView::skip);

    player.setAudioOutput(&audio);
    frameTimer.setTimerType(Qt::PreciseTimer);
    frameTimer.setInterval(16);
    connect(&frameTimer, &QTimer::timeout, this, &StartupView::advanceFrame);
    resetSteps();
}

void StartupView::start() {
    clock.start();
    player.setSource(QUrl("qrc:/assets/love-death-robots-intro-abschnitt.wav"));
    player.play();
    frameTimer.start();
}

void StartupView::resetSteps() {
    retryButton->hide();
    for (int i = 0; i < stepCount; ++i) {
        setStepState(i, StepState::Pending);
    }
    layoutScene();
}

void StartupView::setStepState(int index, StepState state) {
    const auto &row = rows[index];
    const char *status = "Ausstehend";
    const char *textColor = "textSecondary";
    const char *barColor = "accent";
    switch (state) {
        case StepState::Pending: break;
        case StepState::Loading: status = index == 0 ? "Wird geprüft" : "Lädt …"; break;
        case StepState::WaitingForServer: status = "Warte auf Server"; break;
        case StepState::Complete:
            status = "Abgeschlossen";
            textColor = barColor = "success";
            break;
        case StepState::Failed:
            status = "Fehlgeschlagen";
            textColor = "error";
            break;
    }
    const bool busy = state == StepState::Loading || state == StepState::WaitingForServer;
    row.status->setText(QString::fromUtf8(status));
    setLabelColor(*row.status, Theme::color(textColor));
    row.progress->setRange(0, busy ? 0 : 1);
    if (!busy) row.progress->setValue(state == StepState::Complete ? 1 : 0);
    row.progress->setStyleSheet(Theme::style(R"(
        QProgressBar { background: ${borderSubtle}; border: 0; }
        QProgressBar::chunk { background: %1; }
    )").arg(Theme::value(barColor)));
}

void StartupView::setQuote(const QString &text, const QString &authorName) {
    if (phase == Phase::Intro && position < quoteStart) {
        quote->setText(text);
        author->setText(authorName);
    }
}

void StartupView::showRetry() {
    retryButton->show();
    showStatus();
    retryButton->setFocus();
}

void StartupView::setReady() {
    ready = true;
    if (phase == Phase::Status) beginLateTransition();
}

void StartupView::advanceFrame() {
    if (phase == Phase::LateTransition) {
        if (clock.elapsed() >= lateTransitionDuration) finish();
        else layoutScene();
        return;
    }

    qint64 nextPosition = introEnd;
    if (silent || player.mediaStatus() != QMediaPlayer::EndOfMedia) {
        if (!silent) {
            const qint64 reportedPosition = player.position();
            if (reportedPosition > audioPosition) {
                audioPosition = reportedPosition;
                clock.start();
            } else if (player.error() != QMediaPlayer::NoError || clock.elapsed() >= 1800) {
                silent = true;
                audioPosition = position;
                clock.start();
                player.setSource({});
            }
        }

        // Fill in frames between the player's position updates without drifting ahead of the audio.
        const qint64 elapsed = clock.elapsed();
        const qint64 interpolation = player.isPlaying() && audioPosition > 0 ? std::min<qint64>(elapsed, 100) : 0;
        nextPosition = silent ? audioPosition + elapsed : std::min(audioPosition + interpolation, introEnd - 1);
    }

    if (position < transitionStart && nextPosition >= transitionStart && ready) {
        revealingWorkspace = true;
        emit workspaceTransitionStarted();
    }
    position = std::max(position, nextPosition);
    if (position >= introEnd) {
        if (revealingWorkspace) finish();
        else if (ready) beginLateTransition();
        else showStatus();
        return;
    }
    layoutScene();
}

void StartupView::layoutScene() {
    if (phase == Phase::Finished) return;

    const int margin = Theme::metric("spaceXl");
    const int gap = Theme::metric("spaceMd");
    const int rowHeight = Theme::metric("spaceXl");
    const int listWidth = std::max(0, std::min(width() - 2 * margin, 392));
    const int listX = (width() - listWidth) / 2;
    const bool intro = phase == Phase::Intro;
    const bool showRetryButton = !retryButton->isHidden();
    const auto logoSize = logo->sizeHint();
    const auto retrySize = retryButton->sizeHint();
    const int groupHeight = logoSize.height() + margin + stepCount * rowHeight
        + (showRetryButton ? gap + retrySize.height() : 0);
    const int upperLogoY = std::max(gap, (height() - groupHeight) / 2);
    const int centerLogoY = (height() - logoSize.height()) / 2;

    const qreal introExit = eased(position, transitionStart, introEnd);
    const qreal canvas = revealingWorkspace
        ? 1.0 - (intro ? introExit : eased(clock.elapsed(), 0, lateTransitionDuration)) : 1.0;
    if (backgroundOpacity != canvas) {
        backgroundOpacity = canvas;
        update();
    }
    const qreal statusIn = intro ? (revealingWorkspace ? 0.0 : introExit) : 1.0;
    const qreal logoIn = eased(position, 320, 840);
    const qreal logoMove = eased(position, 2260, 2820);
    const qreal listExit = eased(position, 4300, 5200);
    const qreal logoOpacity = intro ? std::max(logoIn * (1.0 - listExit), statusIn) : 1.0;
    const int logoY = intro && position < 5200
        ? qRound(centerLogoY + (upperLogoY - centerLogoY) * logoMove + gap * (1.0 - logoIn - listExit))
        : upperLogoY;
    place(*logo, QRect(QPoint((width() - logoSize.width()) / 2, logoY), logoSize), logoOpacity * canvas);

    const int listY = upperLogoY + logoSize.height() + margin;
    for (int i = 0; i < stepCount; ++i) {
        const qreal rowIn = eased(position, rowStarts[i], rowStarts[i] + 180);
        const qreal rowOpacity = intro ? std::max(rowIn * (1.0 - listExit), statusIn) : 1.0;
        const int rowShift = intro && position < 5200 ? qRound(gap * (1.0 - rowIn - listExit)) : 0;
        place(*rows[i].widget, QRect(listX + rowShift, listY + i * rowHeight, listWidth, rowHeight),
              rowOpacity * canvas);
    }

    const qreal quoteIn = intro && !quote->text().isEmpty() ? eased(position, quoteStart, 5830) : 0.0;
    const qreal authorIn = !author->text().isEmpty() ? eased(position, 6740, 7120) : 0.0;
    if (quoteIn > 0.0 && position < introEnd) {
        const int quoteWidth = std::max(1, std::min(width() - 2 * margin, 688));
        const int quoteX = (width() - quoteWidth) / 2;
        const int authorHeight = author->sizeHint().height();
        const int authorSpace = author->text().isEmpty() ? 0 : authorHeight + gap;
        const int quoteHeight = std::min(quote->heightForWidth(quoteWidth),
                                         std::max(0, height() - 4 * margin - authorSpace));
        const int quoteY = (height() - quoteHeight - authorSpace) / 2;
        const qreal quoteOut = 1.0 - introExit;
        place(*quote, QRect(quoteX, quoteY + qRound(gap * (1.0 - quoteIn)), quoteWidth, quoteHeight), quoteIn * quoteOut);
        place(*author, QRect(quoteX, quoteY + quoteHeight + gap + qRound(gap * (1.0 - authorIn)),
                             quoteWidth, authorHeight), authorIn * quoteOut);
    } else {
        quote->hide();
        author->hide();
    }

    if (showRetryButton) {
        place(*retryButton, QRect(QPoint(listX, listY + stepCount * rowHeight + gap), retrySize), canvas);
    }
}

void StartupView::paintEvent(QPaintEvent *) {
    auto raised = Theme::color("surfaceRaised");
    auto base = Theme::color("surfaceBase");
    raised.setAlphaF(backgroundOpacity);
    base.setAlphaF(backgroundOpacity);
    QLinearGradient background(0, 0, width(), height());
    background.setColorAt(0, raised);
    background.setColorAt(0.75, base);
    QPainter(this).fillRect(rect(), background);
}

void StartupView::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    layoutScene();
}

void StartupView::skip() {
    if (phase != Phase::Intro && phase != Phase::LateTransition) return;
    skipped = true;
    if (ready) finish();
    else showStatus();
}

void StartupView::showStatus() {
    phase = Phase::Status;
    skipShortcut->setEnabled(false);
    frameTimer.stop();
    player.setSource({});
    layoutScene();
}

void StartupView::beginLateTransition() {
    if (skipped) {
        finish();
        return;
    }
    phase = Phase::LateTransition;
    skipShortcut->setEnabled(true);
    revealingWorkspace = true;
    clock.start();
    emit workspaceTransitionStarted();
    layoutScene();
    frameTimer.start();
}

void StartupView::finish() {
    phase = Phase::Finished;
    skipShortcut->setEnabled(false);
    frameTimer.stop();
    player.setSource({});
    emit finished();
}
