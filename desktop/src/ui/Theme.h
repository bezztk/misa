#ifndef DESKTOP_THEME_H
#define DESKTOP_THEME_H

#include <QColor>
#include <QFont>
#include <QPalette>
#include <QSize>
#include <QString>

namespace Theme {
QString value(const char *name);
QColor color(const char *name);
QColor ratingBadgeBackground(int level);
QColor ratingBadgeText(int level);
int metric(const char *name);
QString style(const char *sheet);
QPalette applicationPalette(QPalette palette);

inline QFont::Weight fontWeight(const char *name) {
    return static_cast<QFont::Weight>(metric(name));
}

QSize iconSize(const char *name);

extern const char bookReader[];
extern const char calendarCurrentTimeLabel[];
extern const char calendarCurrentTimeLine[];
extern const char calendarDateLabel[];
extern const char calendarEntrySeparator[];
extern const char calendarEntryTitle[];
extern const char calendarMonthDay[];
extern const char calendarMonthHeading[];
extern const char calendarPastHeading[];
extern const char calendarTodayHeading[];
extern const char calendarToolButton[];
extern const char calendarUpcomingHeading[];
extern const char calendarWeekSurface[];
extern const char calendarWeekdayHeading[];
extern const char chromeBar[];
extern const char comboPopup[];
extern const char comments[];
extern const char contextSections[];
extern const char datePicker[];
extern const char dateTimeButton[];
extern const char dateTimePreview[];
extern const char documentPanel[];
extern const char domainSidebar[];
extern const char domainSidebarViewport[];
extern const char domainView[];
extern const char flatList[];
extern const char flatToolButton[];
extern const char formDialog[];
extern const char ideaPhases[];
extern const char learningAnswer[];
extern const char learningCountdown[];
extern const char learningHint[];
extern const char learningProgress[];
extern const char learningQuestion[];
extern const char learningSession[];
extern const char learningSetTitle[];
extern const char learningSets[];
extern const char learningTable[];
extern const char mainNavigation[];
extern const char mediaDetail[];
extern const char mediaLibrary[];
extern const char navigationList[];
extern const char galleryNavigation[];
extern const char numberPicker[];
extern const char nutritionDetail[];
extern const char navigationSegments[];
extern const char rssSeparator[];
extern const char scrollViewerButton[];
extern const char selfImage[];
extern const char searchField[];
extern const char sectionTabs[];
extern const char shoppingCatalog[];
extern const char splitter[];
extern const char startLearning[];
extern const char tabCloseButton[];
extern const char timePicker[];
extern const char toast[];
extern const char achievementNotification[];
extern const char toolButtonWithoutMenuIndicator[];
extern const char transparentListBackground[];
extern const char transparentScrollArea[];
extern const char workspaceTabs[];
}

#endif // DESKTOP_THEME_H
