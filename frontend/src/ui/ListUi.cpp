#include "ListUi.h"

#include "NavigationListDelegate.h"
#include "Theme.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>

void prepareNavigationList(QListWidget &list) {
    QFont font(Theme::value("navigationFontFamily"));
    font.setPixelSize(Theme::metric("fontRowTitle"));
    font.setWeight(Theme::fontWeight("fontWeightMedium"));
    list.setFont(font);
    list.setFixedWidth(Theme::metric("navigationListWidth"));
    list.setMouseTracking(true);
    list.viewport()->setAttribute(Qt::WA_Hover);
    list.setItemDelegate(new NavigationListDelegate(&list));
    list.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list.setStyleSheet(Theme::style(Theme::navigationList));
}

QLineEdit *addSearchField(QHBoxLayout &layout, const QString &label) {
    auto *bar = layout.parentWidget();
    bar->setObjectName("listSearchBar");
    bar->setStyleSheet(Theme::style(Theme::searchBar));
    const int horizontal = Theme::metric("spacePage");
    const int vertical = Theme::metric("spaceSmall");
    layout.setContentsMargins(horizontal, vertical, horizontal, vertical);

    auto *field = new QLineEdit(bar);
    field->setFrame(false);
    field->setMinimumHeight(Theme::metric("searchFieldHeight"));
    field->setPlaceholderText(label);
    field->setAccessibleName(label);
    field->setClearButtonEnabled(true);
    layout.addWidget(field, 1);
    return field;
}
