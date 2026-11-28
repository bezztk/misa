#ifndef FRONTEND_UILOCALE_H
#define FRONTEND_UILOCALE_H

#include <QLocale>

inline const QLocale &germanUiLocale() {
    static const QLocale locale(QLocale::German, QLocale::Germany);
    return locale;
}

#endif // FRONTEND_UILOCALE_H
