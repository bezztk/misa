#pragma once

#include <QWidget>

class QIcon;
class QPushButton;
class QVBoxLayout;

class EmptyState final : public QWidget {
public:
    EmptyState(
        const QIcon &icon, const QString &title, const QString &description,
        QWidget *parent = nullptr
    );
    QPushButton *addAction(const QIcon &icon, const QString &text);

private:
    QVBoxLayout *layout;
};
