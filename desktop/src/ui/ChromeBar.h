#ifndef DESKTOP_CHROMEBAR_H
#define DESKTOP_CHROMEBAR_H

#include <QWidget>

class QHBoxLayout;
class QLabel;
class QToolButton;
class SpeechController;

class ChromeBar final : public QWidget {
public:
    explicit ChromeBar(QWidget *window, bool showWindowTitle = false);

    void addControl(QWidget *control);
    void addSpeechControls(SpeechController &speech);
    QToolButton *addSettingsButton();

#ifdef Q_OS_WIN
    bool handleNativeEvent(void *message, qintptr *result);
#endif

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QToolButton *createWindowButton(const QString &label);
    void updateWindowIcon();
    void updateMaximizeButton();

    QHBoxLayout *barLayout;
    QLabel *appIcon;
    QWidget *dragArea;
    QToolButton *maximizeButton;
};

#endif // DESKTOP_CHROMEBAR_H
