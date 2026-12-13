#pragma once

#include <QJsonObject>
#include <QSet>
#include <QWidget>

#include <functional>

class ApiClient;
class QLabel;
class QScrollArea;
class QVBoxLayout;

class SelfImageView final : public QWidget {
public:
    enum class EntryKind { Principle, Rule, Boundary, CharacterTrait, Strength, Weakness, LifeGoal };

    explicit SelfImageView(ApiClient &apiClient, QWidget *parent = nullptr);
    void refresh();
    void create(EntryKind kind);
    void toggleArchived();

private:
    void load(std::function<void()> afterLoad = {});
    void render();
    void addTraits(QVBoxLayout &layout);
    QWidget *createTextSection(EntryKind kind, const QString &title, QWidget *parent);
    void connectEntryMenu(QWidget &row, EntryKind kind, const QJsonObject &entry);
    void openEntryMenu(EntryKind kind, const QJsonObject &entry, const QPoint &position);
    void openForm(EntryKind kind, const QJsonObject &entry = {});
    void remove(EntryKind kind, int id);
    void changeArchive(int id, bool archived);
    void changeTraitStatus(int id, const QString &status);
    void showMessage(const QString &text);

    ApiClient &apiClient;
    QLabel *message;
    QScrollArea *scroll;
    QJsonObject entries;
    QSet<int> collapsed;
    unsigned listRequest = 0;
    bool includeArchived = false;
};
