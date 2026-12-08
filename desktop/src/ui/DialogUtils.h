#ifndef DESKTOP_DIALOGUTILS_H
#define DESKTOP_DIALOGUTILS_H

#include "Theme.h"

#include <QString>

#include <optional>

class QApplication;
class QDialog;
class QDialogButtonBox;
class QToolButton;
class QWidget;

enum class DialogBackdropStyle { Standard, Dark };
enum class MediaFileType { Image, ImageOrVideo };

QToolButton *createRemoveButton(QWidget *parent, const QString &label);
void prepareDialog(QDialog &dialog, int minimumWidth = Theme::metric("dialogMinWidth"));
void prepareFormDialog(QDialog &dialog, QDialogButtonBox &buttons, int minimumWidth = Theme::metric("dialogMinWidth"));
int execDialog(QDialog &dialog, bool acceptOnOutsideClick = false,
               DialogBackdropStyle backdropStyle = DialogBackdropStyle::Standard);
void installDialogBackdrop(QApplication &app);

QString showOpenFileDialog(
    QWidget *parent,
    const QString &title,
    const QString &directory = {},
    const QString &filter = {}
);
QString showMediaFileDialog(QWidget *parent, const QString &title, MediaFileType type);
QString showSaveFileDialog(QWidget *parent, const QString &title, const QString &path = {});

std::optional<QString> showTextInputDialog(
    QWidget *parent,
    const QString &title,
    const QString &label,
    const QString &acceptText = "Erstellen",
    const QString &initialValue = {}
);

#endif // DESKTOP_DIALOGUTILS_H
