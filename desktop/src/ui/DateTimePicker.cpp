#include "DateTimePicker.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "DialogUtils.h"
#include "NumberPicker.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCalendarWidget>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QStackedWidget>
#include <QTextCharFormat>
#include <QTimeZone>
#include <QToolButton>
#include <QVBoxLayout>

#include <optional>
#include <utility>

namespace {


QString formatDateTime(const QDateTime &dateTime) {
    return germanUiLocale().toString(dateTime, "d. MMMM yyyy, HH:mm");
}

QString timeLabel(const int value) {
    return QString("%1").arg(value, 2, 10, QChar('0'));
}

QButtonGroup *createTimeGrid(QWidget *page, const QString &title, const int count, const int step) {
    constexpr int columns = 6;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));
    layout->addWidget(new QLabel(title, page));

    auto *grid = new QGridLayout;
    grid->setSpacing(Theme::metric("spaceSm"));
    layout->addLayout(grid);
    layout->addStretch();

    auto *buttons = new QButtonGroup(page);
    for (int index = 0; index < count; ++index) {
        const int value = index * step;
        auto *button = new QToolButton(page);
        button->setText(timeLabel(value));
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        button->setFixedSize(38, 32);
        button->setCheckable(true);
        button->setFocusPolicy(Qt::StrongFocus);
        grid->addWidget(button, index / columns, index % columns);
        buttons->addButton(button, value);
    }
    return buttons;
}

std::optional<QDateTime> selectDateTime(
    QWidget *parent,
    const QString &title,
    const QDateTime &initial,
    const QDateTime &minimum,
    const QDateTime &maximum,
    const DateTimeButton::Mode mode,
    const DateTimeButton::MarkedDateLoader &loadMarkedDates
) {
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setWindowModality(Qt::WindowModal);
    dialog.setLocale(germanUiLocale());

    QPalette palette = dialog.palette();
    palette.setColor(QPalette::Window, Theme::color("surfaceRaised"));
    dialog.setPalette(palette);

    auto *layout = new QVBoxLayout(&dialog);
    auto *selection = new QHBoxLayout;
    selection->setSpacing(Theme::metric("spaceXl"));
    layout->addLayout(selection);

    auto *calendar = new QCalendarWidget(&dialog);
    calendar->setMinimumHeight(220);
    calendar->setFirstDayOfWeek(Qt::Monday);
    calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    if (minimum.isValid()) {
        calendar->setMinimumDate(minimum.date());
    }
    if (maximum.isValid()) {
        calendar->setMaximumDate(maximum.date());
    }
    calendar->setSelectedDate(initial.date());
    calendar->setStyleSheet(Theme::style(Theme::datePicker));
    QTextCharFormat weekend;
    weekend.setForeground(Theme::color("textSecondary"));
    calendar->setWeekdayTextFormat(Qt::Saturday, weekend);
    calendar->setWeekdayTextFormat(Qt::Sunday, weekend);
    selection->addWidget(calendar, 1);

    if (loadMarkedDates) {
        const auto markPage = [calendar, &loadMarkedDates](const int year, const int month) {
            const QDate monthStart(year, month, 1);
            const QDate firstCell = monthStart.addDays(1 - monthStart.dayOfWeek());
            const QDate lastCell = firstCell.addDays(41);
            calendar->setDateTextFormat(QDate(), QTextCharFormat());
            loadMarkedDates(firstCell.addDays(-7), lastCell, *calendar, [calendar, monthStart](const QList<QDate> &dates) {
                if (calendar->yearShown() != monthStart.year() || calendar->monthShown() != monthStart.month()) {
                    return;
                }
                QTextCharFormat marker;
                marker.setFontWeight(QFont::Bold);
                marker.setFontUnderline(true);
                marker.setForeground(Theme::color("accent"));
                for (const QDate &date : dates) {
                    calendar->setDateTextFormat(date, marker);
                }
            });
        };
        QObject::connect(calendar, &QCalendarWidget::currentPageChanged, calendar, markPage);
        markPage(calendar->yearShown(), calendar->monthShown());
    }

    auto *preview = new QLabel(&dialog);
    preview->setWordWrap(true);
    preview->setStyleSheet(Theme::style(Theme::dateTimePreview));
    layout->addWidget(preview);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setText("Übernehmen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (mode == DateTimeButton::Mode::Date) {
        const auto updatePreview = [calendar, preview] {
            preview->setText(germanUiLocale().toString(calendar->selectedDate(), "d. MMMM yyyy"));
        };
        QObject::connect(calendar, &QCalendarWidget::selectionChanged, &dialog, updatePreview);
        updatePreview();
        prepareDialog(dialog, 360);
        calendar->setFocus();
        if (dialog.exec() == QDialog::Accepted) {
            return calendar->selectedDate().startOfDay(initial.timeZone());
        }
        return std::nullopt;
    }

    auto *timePanel = new QWidget(&dialog);
    timePanel->setStyleSheet(Theme::style(Theme::timePicker));
    selection->addWidget(timePanel, 0, Qt::AlignTop);

    auto *timeLayout = new QVBoxLayout(timePanel);
    timeLayout->setContentsMargins(0, 0, 0, 0);
    timeLayout->setSpacing(Theme::metric("spaceSm"));
    auto *timeValue = new QHBoxLayout;
    timeValue->setSpacing(Theme::metric("spaceXs"));
    timeLayout->addLayout(timeValue);
    timeValue->addStretch();

    auto *hours = new QToolButton(timePanel);
    hours->setObjectName("timeHour");
    hours->setAccessibleName("Stunde auswählen");
    hours->setText(timeLabel(initial.time().hour()));
    hours->setToolButtonStyle(Qt::ToolButtonTextOnly);
    hours->setFixedSize(48, Theme::metric("formFieldHeight"));
    timeValue->addWidget(hours);

    auto *separator = new QLabel(":", timePanel);
    separator->setObjectName("timeSeparator");
    timeValue->addWidget(separator);

    auto *minutes = new NumberPicker(timePanel, 2);
    minutes->focusProxy()->setAccessibleName("Minuten");
    minutes->setRange(0, 59);
    minutes->setValue(initial.time().minute());
    minutes->setFixedWidth(88);
    timeValue->addWidget(minutes);
    timeValue->addStretch();

    auto *timePages = new QStackedWidget(timePanel);
    timeLayout->addWidget(timePages);
    auto *hourPage = new QWidget(timePages);
    auto *hourButtons = createTimeGrid(hourPage, "Stunde wählen", 24, 1);
    timePages->addWidget(hourPage);
    hourButtons->button(initial.time().hour())->setChecked(true);

    auto *minutePage = new QWidget(timePages);
    auto *minuteButtons = createTimeGrid(minutePage, "Minute wählen", 12, 5);
    timePages->addWidget(minutePage);

    const auto markMinute = [minuteButtons, minutes] {
        const bool valid = minutes->hasAcceptableInput();
        const int minute = static_cast<int>(minutes->value());
        minuteButtons->setExclusive(false);
        const auto buttons = minuteButtons->buttons();
        for (auto *button : buttons) {
            button->setChecked(valid && minuteButtons->id(button) == minute);
        }
        minuteButtons->setExclusive(true);
    };
    QObject::connect(minutes, &NumberPicker::inputChanged, &dialog, markMinute);
    markMinute();
    QObject::connect(
        qApp, &QApplication::focusChanged, &dialog,
        [minutes, timePages, minutePage](QWidget *, QWidget *current) {
            if (current && (current == minutes || minutes->isAncestorOf(current))) {
                timePages->setCurrentWidget(minutePage);
            }
        }
    );
    QObject::connect(hours, &QToolButton::clicked, &dialog, [timePages, hourPage, hourButtons] {
        timePages->setCurrentWidget(hourPage);
        hourButtons->checkedButton()->setFocus();
    });
    QObject::connect(minuteButtons, &QButtonGroup::idClicked, &dialog, [minutes](const int minute) {
        minutes->setValue(minute);
    });

    QDateTime selected;
    const auto updatePreview = [&] {
        if (!minutes->hasAcceptableInput()) {
            preview->setText("Minuten von 00 bis 59 eingeben.");
            accept->setEnabled(false);
            return;
        }

        const QDate date = calendar->selectedDate();
        const QTime time(hourButtons->checkedId(), static_cast<int>(minutes->value()));
        const QTime initialTime = initial.time();
        const bool unchanged = date == initial.date()
            && time == QTime(initialTime.hour(), initialTime.minute());
        selected = unchanged ? initial : QDateTime(date, time, initial.timeZone());

        const bool validTime = unchanged
            || (selected.isValid() && selected.date() == date && selected.time() == time);
        const bool tooEarly = minimum.isValid() && selected < minimum;
        const bool tooLate = maximum.isValid() && selected > maximum;
        accept->setEnabled(validTime && !tooEarly && !tooLate);
        if (!validTime) {
            preview->setText("Diese Uhrzeit ist an diesem Datum nicht verfügbar.");
        } else if (tooEarly) {
            preview->setText("Frühester Zeitpunkt: " + germanUiLocale().toString(minimum, "d. MMMM yyyy, HH:mm:ss"));
        } else if (tooLate) {
            preview->setText("Spätester Zeitpunkt: " + germanUiLocale().toString(maximum, "d. MMMM yyyy, HH:mm:ss"));
        } else {
            preview->setText(formatDateTime(selected));
        }
    };
    QObject::connect(calendar, &QCalendarWidget::selectionChanged, &dialog, updatePreview);
    QObject::connect(
        hourButtons, &QButtonGroup::idClicked, &dialog,
        [hours, timePages, minutePage, minutes, updatePreview](const int hour) {
            hours->setText(timeLabel(hour));
            timePages->setCurrentWidget(minutePage);
            minutes->setFocus();
            minutes->selectAll();
            updatePreview();
        }
    );
    QObject::connect(minutes, &NumberPicker::inputChanged, &dialog, updatePreview);
    updatePreview();
    prepareDialog(dialog, 620);
    calendar->setFocus();

    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    return selected;
}

} // namespace

DateTimeButton::DateTimeButton(
    const QString &title, const QDateTime &dateTime, QWidget *parent, const Mode mode
) : QPushButton(parent), mode(mode) {
    setAccessibleName(title);
    setObjectName("dateTimeField");
    setCursor(Qt::PointingHandCursor);
    setIcon(Icons::get(Icons::Calendar));
    setIconSize(Theme::iconSize("iconStandard"));
    setStyleSheet(Theme::style(Theme::dateTimeButton));
    setDateTime(dateTime);
    setAutoDefault(false);
    connect(this, &QPushButton::clicked, this, [this, title] {
        const QDateTime now = QDateTime::currentDateTime();
        const QDateTime currentMinute = now.addMSecs(-(now.time().msecsSinceStartOfDay() % 60000));
        QDateTime initial = value.isValid() ? value : qMax(currentMinute, minimumDateTime);
        if (maximumDateTime.isValid()) {
            initial = qMin(initial, maximumDateTime);
        }
        if (const auto selected = selectDateTime(this, title, initial, minimumDateTime, maximumDateTime,
                                                 this->mode, markedDateLoader)) {
            setDateTime(*selected);
        }
    });
}

QDateTime DateTimeButton::dateTime() const {
    return value;
}

void DateTimeButton::setDateTime(const QDateTime &dateTime) {
    const bool changed = value != dateTime;
    value = dateTime;
    const bool dateOnly = mode == Mode::Date;
    const QString format = dateFormat.isEmpty()
        ? (dateOnly ? "ddd, dd.MM.yyyy" : "ddd, dd.MM.yyyy   │   HH:mm") : dateFormat;
    setText(value.isValid()
        ? germanUiLocale().toString(value, format)
        : (dateOnly ? "Datum auswählen" : "Datum und Uhrzeit auswählen"));
    setAccessibleDescription(value.isValid()
        ? germanUiLocale().toString(value, dateOnly ? "dddd, dd.MM.yyyy" : "dddd, dd.MM.yyyy, HH:mm")
        : QString());
    if (changed) {
        emit dateTimeChanged();
    }
}

void DateTimeButton::setDateFormat(const QString &format) {
    dateFormat = format;
    setDateTime(value);
}

void DateTimeButton::setMarkedDateLoader(MarkedDateLoader loader) {
    markedDateLoader = std::move(loader);
}

void DateTimeButton::setMinimumDateTime(const QDateTime &minimum) {
    minimumDateTime = minimum;
    if (value.isValid() && value < minimumDateTime) {
        setDateTime(minimumDateTime);
    }
}

void DateTimeButton::setMaximumDateTime(const QDateTime &maximum) {
    maximumDateTime = maximum;
    if (maximumDateTime.isValid() && value > maximumDateTime) {
        setDateTime(maximumDateTime);
    }
}
