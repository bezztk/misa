#ifndef DESKTOP_UILOCALE_H
#define DESKTOP_UILOCALE_H

#include <QLocale>

inline const QLocale &germanUiLocale() {
    static const QLocale locale(QLocale::German, QLocale::Germany);
    return locale;
}

#endif // DESKTOP_UILOCALE_H
