#ifndef DESKTOP_PERSONVIEW_H
#define DESKTOP_PERSONVIEW_H

#include "../models/Person.h"

#include <QWidget>

class ApiClient;
class QComboBox;
class QLineEdit;
class QListWidget;

class PersonView final : public QWidget {
public:
    explicit PersonView(ApiClient &apiClient, QWidget *parent = nullptr);
    void openCreateDialog();

private:
    void renderCategories();
    void renderPersons();
    void showPersonMenu(const QPoint &position);
    const Person &personById(int id) const;

    ApiClient &apiClient;
    QLineEdit *search;
    QComboBox *categoryFilter;
    QListWidget *list;
    std::vector<Person> persons;
};

#endif // DESKTOP_PERSONVIEW_H
