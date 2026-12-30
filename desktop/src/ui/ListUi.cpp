#include "ListUi.h"

#include "NavigationListDelegate.h"
#include "Theme.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QStyleOptionViewItem>

ElidedLabel::ElidedLabel(const QString &text, QWidget *parent)
    : QLabel(parent), fullText(text.simplified()) {
    setTextFormat(Qt::PlainText);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    setText(fullText);
}

QSize ElidedLabel::sizeHint() const {
    auto hint = QLabel::sizeHint();
    const auto metrics = fontMetrics();
    hint.rwidth() += metrics.horizontalAdvance(fullText) - metrics.horizontalAdvance(text());
    return hint;
}

void ElidedLabel::resizeEvent(QResizeEvent *event) {
    QLabel::resizeEvent(event);
    setText(fontMetrics().elidedText(fullText, Qt::ElideRight, contentsRect().width()));
}

void prepareNavigationList(QListWidget &list) {
    QFont font(Theme::value("fontFamily"));
    font.setPixelSize(Theme::metric("fontTitle"));
    font.setWeight(Theme::fontWeight("fontWeightMedium"));
    list.setFont(font);
    list.setFixedWidth(Theme::metric("navigationListWidth"));
    list.setMouseTracking(true);
    list.viewport()->setAttribute(Qt::WA_Hover);
    list.setItemDelegate(new NavigationListDelegate(&list));
    list.setStyleSheet(Theme::style(Theme::navigationList));
}

void paintListItemFocus(QPainter &painter, const QRect &bounds, const QStyleOptionViewItem &option) {
    if (!option.state.testFlag(QStyle::State_HasFocus)) {
        return;
    }
    painter.save();
    painter.setPen(QPen(Theme::color("borderFocus"), Theme::metric("borderWidth")));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(bounds.adjusted(0, 0, -1, -1));
    painter.restore();
}

void paintListItemState(QPainter &painter, const QRect &bounds, const QStyleOptionViewItem &option,
                        const bool showSelectedFocusBorder) {
    const bool selected = option.state.testFlag(QStyle::State_Selected);
    if (selected) {
        painter.fillRect(bounds, Theme::color("stateSelected"));
    } else if (option.state.testFlag(QStyle::State_MouseOver)) {
        painter.fillRect(bounds, Theme::color("stateHover"));
    }

    if (!selected || showSelectedFocusBorder) {
        paintListItemFocus(painter, bounds, option);
    }
}

QLineEdit *addSearchField(QHBoxLayout &layout, const QString &label) {
    auto *field = new QLineEdit(layout.parentWidget());
    field->setStyleSheet(Theme::style(Theme::searchField));
    field->setFixedHeight(Theme::metric("formFieldHeight"));
    field->setPlaceholderText(label);
    field->setAccessibleName(label);
    field->setClearButtonEnabled(true);
    layout.addWidget(field, 1);
    return field;
}

QComboBox *addFilterComboBox(QBoxLayout &layout, const QString &label) {
    auto *filter = new QComboBox(layout.parentWidget());
    filter->setFixedHeight(Theme::metric("formFieldHeight"));
    filter->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    filter->setMinimumContentsLength(1);
    filter->setAccessibleName(label);
    layout.addWidget(filter);
    return filter;
}
