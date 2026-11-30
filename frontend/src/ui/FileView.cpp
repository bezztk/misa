#include "FileView.h"

#include "ContextMenuStyle.h"
#include "DialogUtils.h"
#include "Theme.h"
#include "UiLocale.h"
#include "../api/ApiClient.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QStyle>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
FileLocation child(const FileLocation &directory, const QString &name) {
    return {directory.root, directory.path.isEmpty() ? name : directory.path + '/' + name};
}

QString accessText(const bool writable) {
    return writable ? "Lesen und schreiben" : "Nur lesen";
}
}

FileView::FileView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    const int padding = Theme::metric("spaceXl");
    const int spacing = Theme::metric("spaceSm");
    layout->setContentsMargins(padding, spacing, padding, spacing);
    layout->setSpacing(spacing);

    auto *toolbar = new QHBoxLayout;
    toolbar->setSpacing(spacing);
    breadcrumbs = new QHBoxLayout;
    breadcrumbs->setSpacing(Theme::metric("spaceXs"));
    toolbar->addLayout(breadcrumbs);
    toolbar->addStretch();
    permissions = new QLabel(this);
    permissions->setStyleSheet(QString("color: %1").arg(Theme::value("textSecondary")));
    toolbar->addWidget(permissions);
    auto *refreshButton = new QToolButton(this);
    refreshButton->setIcon(style()->standardIcon(QStyle::SP_BrowserReload));
    refreshButton->setToolTip("Aktualisieren");
    refreshButton->setAccessibleName("Aktualisieren");
    refreshButton->setAutoRaise(true);
    connect(refreshButton, &QToolButton::clicked, this, &FileView::refresh);
    toolbar->addWidget(refreshButton);
    layout->addLayout(toolbar);

    table = new QTableWidget(0, 4, this);
    table->setAccessibleName("Dateien und Ordner");
    table->setHorizontalHeaderLabels({"Name", "Typ", "Größe", "Geändert"});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->setFrameShape(QFrame::NoFrame);
    table->setStyleSheet(Theme::style(Theme::learningTable));
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table, &QTableWidget::cellDoubleClicked, this, [this](const int row) { openRow(row); });
    connect(table, &QTableWidget::customContextMenuRequested, this, &FileView::showContextMenu);
    layout->addWidget(table, 1);

    rebuildBreadcrumbs();
    refresh();
}

void FileView::openDirectory(FileLocation directory) {
    requestedDirectory = directory;
    const int request = ++listingRequest;
    if (directory.root.isEmpty()) {
        apiClient.getFileRoots(*this, [this, request](std::vector<FileRoot> received) {
            if (request != listingRequest) {
                return;
            }
            current = {};
            roots = std::move(received);
            entries.clear();
            table->setRowCount(0);
            table->setRowCount(static_cast<int>(roots.size()));
            const QIcon folder = style()->standardIcon(QStyle::SP_DirIcon);
            for (int row = 0; row < table->rowCount(); ++row) {
                const auto &root = roots[row];
                table->setItem(row, 0, new QTableWidgetItem(folder, root.name));
                table->setItem(row, 1, new QTableWidgetItem(accessText(root.writable)));
            }
            rebuildBreadcrumbs();
        });
        return;
    }

    apiClient.getFileEntries(directory, *this, [this, directory, request](std::vector<FileEntry> received) {
        if (request != listingRequest) {
            return;
        }
        current = directory;
        entries = std::move(received);
        table->setRowCount(0);
        table->setRowCount(static_cast<int>(entries.size()));
        const QIcon folder = style()->standardIcon(QStyle::SP_DirIcon);
        const QIcon file = style()->standardIcon(QStyle::SP_FileIcon);
        const auto &locale = germanUiLocale();
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto &entry = entries[row];
            auto *name = new QTableWidgetItem(entry.directory ? folder : file, entry.name);
            name->setToolTip(entry.name);
            table->setItem(row, 0, name);
            table->setItem(row, 1, new QTableWidgetItem(entry.directory ? "Ordner" : "Datei"));
            if (!entry.directory) {
                auto *size = new QTableWidgetItem(locale.formattedDataSize(entry.size));
                size->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                table->setItem(row, 2, size);
            }
            table->setItem(row, 3, new QTableWidgetItem(locale.toString(entry.modifiedAt.toLocalTime(), QLocale::ShortFormat)));
        }
        rebuildBreadcrumbs();
    });
}

void FileView::rebuildBreadcrumbs() {
    while (auto *item = breadcrumbs->takeAt(0)) {
        item->widget()->deleteLater();
        delete item;
    }
    const auto addButton = [this](const QString &text, const FileLocation &directory) {
        auto *button = new QToolButton(this);
        button->setText(text);
        button->setAutoRaise(true);
        connect(button, &QToolButton::clicked, this, [this, directory] { openDirectory(directory); });
        if (breadcrumbs->count() > 0) {
            breadcrumbs->addWidget(new QLabel("›", this));
        }
        breadcrumbs->addWidget(button);
    };
    addButton("Dateien", {});
    const auto root = std::ranges::find(roots, current.root, &FileRoot::id);
    permissions->clear();
    if (root == roots.end()) {
        return;
    }
    permissions->setText(accessText(root->writable));
    FileLocation directory{root->id, {}};
    addButton(root->name, directory);
    for (const auto &part : current.path.split('/', Qt::SkipEmptyParts)) {
        directory = child(directory, part);
        addButton(part, directory);
    }
}

void FileView::openRow(const int row) {
    if (current.root.isEmpty()) {
        openDirectory({roots[row].id, {}});
    } else {
        const auto &entry = entries[row];
        const FileLocation location = child(current, entry.name);
        if (entry.directory) {
            openDirectory(location);
        } else {
            download(location, entry.name);
        }
    }
}

void FileView::showContextMenu(const QPoint &position) {
    const int row = table->indexAt(position).row();
    const FileLocation directory = current;
    QMenu menu(this);
    if (directory.root.isEmpty()) {
        if (row >= 0) {
            const FileLocation root{roots[row].id, {}};
            menu.addAction("Öffnen", this, [this, root] { openDirectory(root); });
        }
        menu.addAction("Aktualisieren", this, &FileView::refresh);
        menu.exec(table->viewport()->mapToGlobal(position));
        return;
    }

    const auto root = std::ranges::find(roots, directory.root, &FileRoot::id);
    const bool writable = root != roots.end() && root->writable;
    if (row >= 0) {
        const FileEntry entry = entries[row];
        const FileLocation location = child(directory, entry.name);
        if (entry.directory) {
            menu.addAction("Öffnen", this, [this, location] { openDirectory(location); });
        } else {
            menu.addAction("Herunterladen", this, [this, location, entry] { download(location, entry.name); });
        }
        menu.addAction(QIcon(":/assets/icons/actions/copy.png"), "Kopieren", this, [this, location, entry] {
            pendingTransfer = Transfer{location, entry.name, false};
        });
        if (writable) {
            menu.addAction("Ausschneiden", this, [this, location, entry] {
                pendingTransfer = Transfer{location, entry.name, true};
            });
            menu.addAction(QIcon(":/assets/icons/actions/edit.png"), "Umbenennen", this, [this, location, entry] {
                const auto name = showTextInputDialog(this, "Umbenennen", "Name", "Speichern", entry.name);
                if (name && !name->isEmpty()) {
                    apiClient.renameFile(location, *name, *this, [this](bool success) {
                        if (success) { refresh(); }
                    });
                }
            });
            menu.addAction(contextMenuDeleteIcon(), "Löschen", this, [this, location, entry] {
                const QString question = entry.directory
                    ? QString("„%1“ und seinen gesamten Inhalt löschen?").arg(entry.name)
                    : QString("„%1“ löschen?").arg(entry.name);
                if (QMessageBox::question(this, "Löschen", question,
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                    apiClient.deleteFile(location, *this, [this](bool success) {
                        if (success) { refresh(); }
                    });
                }
            });
        }
        menu.addSeparator();
    }
    if (writable) {
        const FileLocation destination = row >= 0 && entries[row].directory
            ? child(directory, entries[row].name) : directory;
        menu.addAction("Einfügen", this, [this, destination] { paste(destination); })
            ->setEnabled(pendingTransfer.has_value());
        menu.addAction("Datei hochladen", this, [this, directory] { upload(directory); });
        menu.addAction("Neuer Ordner", this, [this, directory] { createEntry(directory, true); });
        menu.addAction("Neue Datei", this, [this, directory] { createEntry(directory, false); });
        menu.addSeparator();
    }
    menu.addAction("Aktualisieren", this, &FileView::refresh);
    menu.exec(table->viewport()->mapToGlobal(position));
}

void FileView::createEntry(const FileLocation &directory, const bool folder) {
    const auto name = showTextInputDialog(this, folder ? "Neuer Ordner" : "Neue Datei", "Name", "Erstellen");
    if (name && !name->isEmpty()) {
        apiClient.createFile(child(directory, *name), folder, *this, [this](bool success) {
            if (success) { refresh(); }
        });
    }
}

void FileView::upload(const FileLocation &directory) {
    const QString file = QFileDialog::getOpenFileName(this, "Datei hochladen");
    if (!file.isEmpty()) {
        apiClient.uploadFile(child(directory, QFileInfo(file).fileName()), file, *this, [this](bool success) {
            if (success) { refresh(); }
        });
    }
}

void FileView::download(const FileLocation &entry, const QString &name) {
    const QString file = QFileDialog::getSaveFileName(this, "Datei herunterladen", name);
    if (!file.isEmpty()) {
        apiClient.downloadFile(entry, file);
    }
}

void FileView::paste(const FileLocation &directory) {
    const Transfer transfer = *pendingTransfer;
    apiClient.transferFile(transfer.source, child(directory, transfer.name), transfer.moving, *this,
        [this, transfer](const bool success) {
            if (success) {
                if (transfer.moving && pendingTransfer == transfer) {
                    pendingTransfer.reset();
                }
                refresh();
            }
        });
}

void FileView::refresh() {
    openDirectory(requestedDirectory);
}
