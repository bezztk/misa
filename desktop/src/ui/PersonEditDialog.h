#ifndef DESKTOP_PERSONEDITDIALOG_H
#define DESKTOP_PERSONEDITDIALOG_H

class ApiClient;
class QWidget;
struct Person;

void showPersonEditDialog(QWidget *parent, ApiClient &apiClient, Person person);

#endif // DESKTOP_PERSONEDITDIALOG_H
