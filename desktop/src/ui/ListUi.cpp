#include "ListUi.h"

#include "ChipStyle.h"
#include "FlowLayout.h"
#include "NavigationListDelegate.h"
#include "Theme.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QScrollArea>
#include <QStyleOptionViewItem>
#include <QToolButton>
#include <QVBoxLayout>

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
    font.setPixelSize(Theme::metric("fontBody"));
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

QScrollArea *createTagScrollArea(QWidget *parent) {
    auto *scroll = new QScrollArea(parent);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setPalette(Theme::surfacePalette("surfaceBase"));
    scroll->viewport()->setAutoFillBackground(true);
    return scroll;
}

FlowLayout &addTagSection(QVBoxLayout &layout, const QString &title, const QString &type) {
    auto *section = new QVBoxLayout;
    section->setSpacing(Theme::metric("spaceXs"));
    auto *heading = new QLabel(layout.parentWidget());
    heading->setTextFormat(Qt::PlainText);
    heading->setText(QStringLiteral("%1 (%2)").arg(title, type));
    heading->setWordWrap(true);
    QFont font = heading->font();
    font.setPixelSize(Theme::metric("fontTitle"));
    font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    heading->setFont(font);
    section->addWidget(heading);
    auto *row = new FlowLayout;
    row->setRowSpacing(Theme::metric("spaceXs"));
    section->addLayout(row);
    layout.addLayout(section);
    return *row;
}

QToolButton *createTagChip(QWidget *parent, const TagListItem &tag, const bool checked) {
    static const QString states = Theme::style(R"(
        QToolButton[tagChip="true"] { border: ${accentBorderWidth}px solid transparent; }
        QToolButton[tagChip="true"]:enabled:hover { border: ${accentBorderWidth}px solid ${borderControl}; }
        QToolButton[tagChip="true"]:focus {
            border: ${accentBorderWidth}px dashed ${borderFocus};
            color: %1;
        }
        QToolButton[tagChip="true"]:checked,
        QToolButton[tagChip="true"]:checked:focus,
        QToolButton[tagChip="true"]:enabled:checked:hover {
            border: ${accentBorderWidth}px solid ${accent};
            color: %1;
        }
    )");
    auto *chip = new QToolButton(parent);
    chip->setProperty("tagChip", true);
    const auto &color = tag.appearance.color;
    chip->setStyleSheet(ChipStyle::tagButtonStyle(color) + states.arg(ChipStyle::tagForeground(color).name()));
    chip->setText(ChipStyle::tagLabel(tag.name).replace(u'&', QStringLiteral("&&")));
    chip->setIcon(tag.appearance.icon);
    chip->setIconSize(Theme::iconSize("iconSmall"));
    chip->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    chip->setAccessibleName(tag.name);
    chip->setMinimumWidth(1);
    chip->setCheckable(true);
    chip->setChecked(checked);
    chip->setFocusPolicy(Qt::StrongFocus);
    return chip;
}
