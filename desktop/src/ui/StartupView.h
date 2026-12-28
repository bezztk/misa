#pragma once

#include <QAudioOutput>
#include <QElapsedTimer>
#include <QMediaPlayer>
#include <QTimer>
#include <QWidget>

#include <array>

class QLabel;
class QProgressBar;
class QPushButton;
class QShortcut;

class StartupView final : public QWidget {
    Q_OBJECT

public:
    static constexpr int stepCount = 9;
    enum class StepState { Pending, Loading, WaitingForServer, Complete, Failed };

    explicit StartupView(const std::array<QString, stepCount> &stepNames, QWidget *parent = nullptr);

    void start();
    void resetSteps();
    void setStepState(int index, StepState state);
    void setQuote(const QString &text, const QString &authorName);
    void showRetry();
    void setReady();

signals:
    void retryRequested();
    void workspaceTransitionStarted();
    void finished();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    enum class Phase { Intro, Status, LateTransition, Finished };

    struct StepRow {
        QWidget *widget;
        QLabel *name;
        QLabel *status;
        QProgressBar *progress;
    };

    void advanceFrame();
    void layoutScene();
    void skip();
    void showStatus();
    void beginLateTransition();
    void finish();

    std::array<StepRow, stepCount> rows{};
    QWidget *logo;
    QLabel *quote;
    QLabel *author;
    QPushButton *retryButton;
    QShortcut *skipShortcut;
    QAudioOutput audio;
    QMediaPlayer player;
    QTimer frameTimer;
    QElapsedTimer clock;
    Phase phase = Phase::Intro;
    qint64 audioPosition = 0;
    qint64 position = 0;
    qreal backgroundOpacity = 1.0;
    bool silent = false;
    bool ready = false;
    bool skipped = false;
    bool revealingWorkspace = false;
};
