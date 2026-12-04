#ifndef DESKTOP_IDEALINK_H
#define DESKTOP_IDEALINK_H

#include "EntryLink.h"

class ApiClient;
struct Idea;

class IdeaLink final : public EntryLink {
public:
    IdeaLink(ApiClient &apiClient, const Idea &idea, QWidget *parent);
};

#endif // DESKTOP_IDEALINK_H
