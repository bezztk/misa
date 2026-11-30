#ifndef FRONTEND_CHROMEBAR_H
#define FRONTEND_CHROMEBAR_H

#include <QWidget>

class QHBoxLayout;
class QLabel;
class QToolButton;

class ChromeBar final : public QWidget {
public:
    explicit ChromeBar(QWidget *window);

    void addControl(QWidget *control);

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

#endif // FRONTEND_CHROMEBAR_H
