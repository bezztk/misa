#pragma once

#include "../models/FileEntry.h"

#include <QWidget>
#include <optional>
#include <vector>

class ApiClient;
class QHBoxLayout;
class QLabel;
class QTableWidget;

class FileView final : public QWidget {
public:
    explicit FileView(ApiClient &apiClient, QWidget *parent = nullptr);

private:
    struct Transfer {
        FileLocation source;
        QString name;
        bool moving;

        bool operator==(const Transfer &) const = default;
    };

    void openDirectory(FileLocation directory);
    void openRow(int row);
    void rebuildBreadcrumbs();
    void showContextMenu(const QPoint &position);
    void createEntry(const FileLocation &directory, bool folder);
    void upload(const FileLocation &directory);
    void download(const FileLocation &entry, const QString &name);
    void paste(const FileLocation &directory);
    void refresh();

    ApiClient &apiClient;
    QHBoxLayout *breadcrumbs;
    QLabel *permissions;
    QTableWidget *table;
    std::vector<FileRoot> roots;
    std::vector<FileEntry> entries;
    FileLocation current;
    FileLocation requestedDirectory;
    std::optional<Transfer> pendingTransfer;
    int listingRequest = 0;
};
