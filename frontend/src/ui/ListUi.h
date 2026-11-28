#ifndef FRONTEND_LISTUI_H
#define FRONTEND_LISTUI_H

class QHBoxLayout;
class QLineEdit;
class QListWidget;
class QString;

void prepareNavigationList(QListWidget &list);
QLineEdit *addSearchField(QHBoxLayout &layout, const QString &label);

#endif // FRONTEND_LISTUI_H
