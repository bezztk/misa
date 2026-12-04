#ifndef DESKTOP_IDEAEDITDIALOG_H
#define DESKTOP_IDEAEDITDIALOG_H

class ApiClient;
class QWidget;
struct Idea;

void showIdeaEditDialog(QWidget *parent, ApiClient &apiClient, Idea idea);

#endif // DESKTOP_IDEAEDITDIALOG_H
