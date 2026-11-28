#ifndef FRONTEND_DIALOGUTILS_H
#define FRONTEND_DIALOGUTILS_H

#include "Theme.h"

#include <QString>

#include <optional>

class QDialog;
class QDialogButtonBox;
class QToolButton;
class QWidget;

QToolButton *createRemoveButton(QWidget *parent, const QString &label);
void prepareDialog(QDialog &dialog, int minimumWidth = Theme::metric("dialogMinWidth"));
void prepareFormDialog(QDialog &dialog, QDialogButtonBox &buttons, int minimumWidth = Theme::metric("dialogMinWidth"));
int execDialog(QDialog &dialog, bool acceptOnOutsideClick = false);

std::optional<QString> showTextInputDialog(
    QWidget *parent,
    const QString &title,
    const QString &label,
    const QString &acceptText = "Erstellen",
    const QString &initialValue = {}
);

#endif // FRONTEND_DIALOGUTILS_H
