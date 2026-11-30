#ifndef DESKTOP_NUMBERPICKER_H
#define DESKTOP_NUMBERPICKER_H

#include <QWidget>

class QDoubleSpinBox;

class NumberPicker final : public QWidget {
    Q_OBJECT

public:
    explicit NumberPicker(QWidget *parent, int minimumDigits = 1);

    qint64 value() const;
    void setValue(qint64 value);
    void setRange(qint64 minimum, qint64 maximum);
    void setSuffix(const QString &suffix);
    bool hasAcceptableInput() const;
    void selectAll();

signals:
    void inputChanged();

private:
    QDoubleSpinBox *input;
};

#endif // DESKTOP_NUMBERPICKER_H
