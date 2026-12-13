#pragma once

#include <QWidget>

class ApiClient;
class PrinciplesSection;

class SelfImageView final : public QWidget {
public:
    enum class EntryKind { Principle, Rule, Boundary };

    explicit SelfImageView(ApiClient &apiClient, QWidget *parent = nullptr);
    void refresh();
    void create(EntryKind kind);
    void toggleArchived();

private:
    PrinciplesSection *principles;
};
