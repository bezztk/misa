#ifndef DESKTOP_UILOCALE_H
#define DESKTOP_UILOCALE_H

#include <QLocale>

inline const QLocale &germanUiLocale() {
    static const QLocale locale(QLocale::German, QLocale::Germany);
    return locale;
}

inline QString euroPrice(QString price) {
    bool valid = false;
    const double value = price.toDouble(&valid);
    return valid ? germanUiLocale().toCurrencyString(value, "€") : price.replace('.', ',') + " €";
}

#endif // DESKTOP_UILOCALE_H
