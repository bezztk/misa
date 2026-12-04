#ifndef DESKTOP_EXPANSIONBUTTON_H
#define DESKTOP_EXPANSIONBUTTON_H

#include <QToolButton>

class ExpansionButton final : public QToolButton {
public:
    ExpansionButton(const QString &title, bool expanded, QWidget *parent);
};

#endif // DESKTOP_EXPANSIONBUTTON_H
