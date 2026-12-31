#pragma once

#include <QIcon>
#include <QListWidget>

#include <optional>
#include <vector>

class SidebarNavigation final : public QListWidget {
    Q_OBJECT

public:
    struct Entry {
        int id;
        QString label;
        QIcon icon = {};
        std::optional<qint64> count = {};
        bool startsGroup = false;
        bool keepIconColors = false;
    };

    explicit SidebarNavigation(const QString &name, QWidget *parent = nullptr);
    void setEntries(const std::vector<Entry> &entries);
    void setEntryCount(int id, qint64 count);
    int currentId() const;
    void selectEntry(int id);
    void setCompact(bool compact);
    bool isCompact() const { return compact; }

signals:
    void entryChanged(int id);
    void entryMenuRequested(int id, const QPoint &globalPosition);

private:
    QListWidgetItem *findEntry(int id) const;
    bool compact = false;
};
