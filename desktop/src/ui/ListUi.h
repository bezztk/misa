#ifndef DESKTOP_LISTUI_H
#define DESKTOP_LISTUI_H

class QComboBox;
class QHBoxLayout;
class QLineEdit;
class QListWidget;
class QPainter;
class QRect;
class QStyleOptionViewItem;
class QString;

void prepareNavigationList(QListWidget &list);
void paintListItemState(QPainter &painter, const QRect &bounds, const QStyleOptionViewItem &option,
                        bool showSelectedFocusBorder = true);
QLineEdit *addSearchField(QHBoxLayout &layout, const QString &label);
QComboBox *addFilterComboBox(QHBoxLayout &layout, const QString &label);

#endif // DESKTOP_LISTUI_H
