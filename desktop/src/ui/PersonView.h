#ifndef DESKTOP_PERSONVIEW_H
#define DESKTOP_PERSONVIEW_H

#include "ViewTemplate.h"
#include "../models/Person.h"

#include <optional>

class ApiClient;
class QListWidget;

class PersonView final : public ViewTemplate {
public:
    explicit PersonView(ApiClient &apiClient, QWidget *parent = nullptr);
    void showPerson(int id);

private:
    void openCreateDialog();
    void renderPersons();
    void showPersonMenu(const QPoint &position);
    const Person &personById(int id) const;

    ApiClient &apiClient;
    QListWidget *list;
    std::vector<Person> persons;
    std::optional<int> personToShow;
};

#endif // DESKTOP_PERSONVIEW_H
