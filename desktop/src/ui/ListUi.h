#ifndef DESKTOP_LISTUI_H
#define DESKTOP_LISTUI_H

#include <QLabel>

class QBoxLayout;
class QComboBox;
class QHBoxLayout;
class QLineEdit;
class QListWidget;
class QPainter;
class QRect;
class QStyleOptionViewItem;

class ElidedLabel final : public QLabel {
public:
    ElidedLabel(const QString &text, QWidget *parent);
    QSize sizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    QString fullText;
};

void prepareNavigationList(QListWidget &list);
void paintListItemFocus(QPainter &painter, const QRect &bounds, const QStyleOptionViewItem &option);
void paintListItemState(QPainter &painter, const QRect &bounds, const QStyleOptionViewItem &option,
                        bool showSelectedFocusBorder = true);
QLineEdit *addSearchField(QHBoxLayout &layout, const QString &label);
QComboBox *addFilterComboBox(QBoxLayout &layout, const QString &label);

#endif // DESKTOP_LISTUI_H
