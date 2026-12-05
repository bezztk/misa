#ifndef DESKTOP_IDEALINK_H
#define DESKTOP_IDEALINK_H

#include "EntryLink.h"

class ApiClient;
struct Idea;

class IdeaLink final : public EntryLink {
public:
    IdeaLink(ApiClient &apiClient, const Idea &idea, QWidget *parent);
    IdeaLink(ApiClient &apiClient, int id, const QString &title, QWidget *parent,
             Presentation presentation = Presentation::Compact);
};

#endif // DESKTOP_IDEALINK_H
