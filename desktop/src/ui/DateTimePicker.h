#ifndef DESKTOP_DATETIMEPICKER_H
#define DESKTOP_DATETIMEPICKER_H

#include <QDateTime>
#include <QList>
#include <QPushButton>

#include <functional>

class DateTimeButton final : public QPushButton {
    Q_OBJECT

public:
    enum class Mode { DateTime, Date };
    using MarkedDateLoader = std::function<void(
        const QDate &, const QDate &, QObject &, std::function<void(const QList<QDate> &)>)>;

    DateTimeButton(const QString &title, const QDateTime &dateTime, QWidget *parent, Mode mode = Mode::DateTime);

    QDateTime dateTime() const;
    void setDateTime(const QDateTime &dateTime);
    void setMinimumDateTime(const QDateTime &minimum);
    void setMaximumDateTime(const QDateTime &maximum);
    void setDateFormat(const QString &format);
    void setMarkedDateLoader(MarkedDateLoader loader);

signals:
    void dateTimeChanged();

private:
    Mode mode;
    QDateTime value;
    QDateTime minimumDateTime;
    QDateTime maximumDateTime;
    QString dateFormat;
    MarkedDateLoader markedDateLoader;
};

#endif // DESKTOP_DATETIMEPICKER_H
