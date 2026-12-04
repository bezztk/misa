#ifndef DESKTOP_IDEAVIEW_H
#define DESKTOP_IDEAVIEW_H

#include "../api/ApiClient.h"

#include <QWidget>

#include <optional>
#include <vector>

class QScrollArea;
class QVBoxLayout;

class IdeaView final : public QWidget {
    Q_OBJECT

public:
    explicit IdeaView(ApiClient &apiClient, QWidget *parent = nullptr);
    void refreshMetadata();
    void openCreateDialog();
    void showIdea(int id);

signals:
    void openContextRequested(int id);

private:
    void renderIdeas();
    QWidget *createRow(const Idea &idea, QWidget *parent);
    Idea *ideaById(int id);
    void openEditDialog(int id);
    void openComments(int id);

    ApiClient &apiClient;
    std::vector<Idea> ideas;
    std::vector<Context> contexts;
    QScrollArea *scroll;
    QVBoxLayout *phaseLayout;
    std::optional<int> linkedIdeaId;
    bool revealLinkedIdea = false;
};

#endif // DESKTOP_IDEAVIEW_H
