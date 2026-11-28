#include "ListUi.h"

#include "NavigationListDelegate.h"
#include "Theme.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QStyleOptionViewItem>

void prepareNavigationList(QListWidget &list) {
    QFont font(Theme::value("fontFamily"));
    font.setPixelSize(Theme::metric("fontTitle"));
    font.setWeight(Theme::fontWeight("fontWeightMedium"));
    list.setFont(font);
    list.setFixedWidth(Theme::metric("navigationListWidth"));
    list.setMouseTracking(true);
    list.viewport()->setAttribute(Qt::WA_Hover);
    list.setItemDelegate(new NavigationListDelegate(&list));
    list.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list.setStyleSheet(Theme::style(Theme::navigationList));
}

void paintListItemState(QPainter &painter, const QRect &bounds, const QStyleOptionViewItem &option) {
    if (option.state.testFlag(QStyle::State_Selected)) {
        painter.fillRect(bounds, Theme::color("stateSelected"));
    } else if (option.state.testFlag(QStyle::State_MouseOver)) {
        painter.fillRect(bounds, Theme::color("stateHover"));
    }

    if (option.state.testFlag(QStyle::State_HasFocus)) {
        painter.save();
        painter.setPen(QPen(Theme::color("borderFocus"), Theme::metric("borderWidth")));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(bounds.adjusted(0, 0, -1, -1));
        painter.restore();
    }
}

QLineEdit *addSearchField(QHBoxLayout &layout, const QString &label) {
    auto *bar = layout.parentWidget();
    bar->setObjectName("listSearchBar");
    bar->setStyleSheet(Theme::style(Theme::searchBar));
    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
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
