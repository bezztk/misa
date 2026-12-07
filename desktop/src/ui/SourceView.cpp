#include "SourceView.h"
#include "resources/Icons.h"
#include "Theme.h"

#include "DialogUtils.h"
#include "ListUi.h"
#include "../api/ApiClient.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFormLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace {
constexpr int allCategories = -1;
constexpr int sourceIndexRole = Qt::UserRole;
constexpr int subtitleRole = Qt::UserRole + 1;
constexpr int urlRole = Qt::UserRole + 2;
constexpr int categoryIdRole = Qt::UserRole + 3;

class SourceCardDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        if (!index.parent().isValid()) {
            const QFontMetrics metrics(categoryFont(option.font));
            return {0, metrics.height() + 2 * Theme::metric("spaceMd")};
        }
        return {0, index.data(sourceIndexRole).isValid() ? 58 : Theme::metric("spaceLg")};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const QRect row = option.rect;
        if (!index.parent().isValid()) {
            const int inset = Theme::metric("spaceLg");
            const QRect label = row.adjusted(inset, 0, -inset, 0);
            const QFont font = categoryFont(option.font);
            painter->save();
            painter->fillRect(row, Theme::color("surfaceInput"));
            painter->setFont(font);
            painter->setPen(Theme::color("textPrimary"));
            painter->drawText(label, Qt::AlignVCenter | Qt::TextSingleLine,
                              QFontMetrics(font).elidedText(index.data().toString(), Qt::ElideRight, label.width()));
            painter->restore();
            return;
        }
        if (!index.data(sourceIndexRole).isValid()) {
            return;
        }
        const QRect action = openButtonRect(row);
        const QIcon fileIcon = index.data(Qt::DecorationRole).value<QIcon>();
        const int left = row.left() + 24 + (fileIcon.isNull() ? 0 : 44);
        const int width = qMax(0, action.left() - left - 8);
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        const QColor foreground = option.palette.text().color();
        painter->save();
        painter->setClipRect(row);
        paintListItemState(*painter, row, option, false);
        if (!fileIcon.isNull()) {
            fileIcon.paint(painter, QRect(row.left() + 24, row.center().y() - 15, 32, 32));
        }

        auto font = option.font;
        font.setPixelSize(Theme::metric("fontTitle"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(foreground);
        constexpr int textFlags = Qt::AlignVCenter | Qt::TextSingleLine;
        painter->drawText(QRect(left, row.top() + 8, width, 22), textFlags,
                          QFontMetrics(font).elidedText(index.data().toString(), Qt::ElideRight, width));

        font.setPixelSize(Theme::metric("fontCaption"));
        font.setWeight(Theme::fontWeight("fontWeightNormal"));
        painter->setFont(font);
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(QRect(left, row.top() + 30, width, 18), textFlags,
                          QFontMetrics(font).elidedText(index.data(subtitleRole).toString(), Qt::ElideRight, width));

        painter->setOpacity(hovered ? 0.95 : 0.65);
        openIcon.paint(painter, action.adjusted(6, 6, -6, -6));
        painter->setOpacity(1.0);
        painter->setPen(Theme::color("borderSubtle"));
        painter->drawLine(row.bottomLeft(), row.bottomRight());
        painter->restore();
    }

    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override {
        if (!index.data(sourceIndexRole).isValid()) {
            return false;
        }
        const auto type = event->type();
        if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonRelease
            && type != QEvent::MouseButtonDblClick) {
            return QStyledItemDelegate::editorEvent(event, model, option, index);
        }
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton) {
            return false;
        }

        const bool hit = openButtonRect(option.rect).contains(mouse->position().toPoint());
        if (type == QEvent::MouseButtonDblClick && !hit) {
            QDesktopServices::openUrl(index.data(urlRole).toUrl());
            return true;
        }
        if (type != QEvent::MouseButtonRelease) {
            pressedItem = hit ? index : QModelIndex{};
            return hit;
        }

        const bool pressedHere = pressedItem == index;
        pressedItem = QModelIndex{};
        if (pressedHere && hit) {
            QDesktopServices::openUrl(index.data(urlRole).toUrl());
        }
        return pressedHere || hit;
    }

private:
    static QFont categoryFont(QFont font) {
        font.setPixelSize(Theme::metric("fontHeading"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        return font;
    }

    static QRect openButtonRect(const QRect &row) {
        return {row.right() - 24 - 28 + 1, row.top() + 6, 28, 28};
    }

    QPersistentModelIndex pressedItem;
    const QIcon openIcon = Icons::get(Icons::Open);
};
}

SourceView::SourceView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));

    auto *toolbar = new QHBoxLayout;
    layout->addLayout(toolbar);
    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
    toolbar->setContentsMargins(horizontal, vertical, horizontal, vertical);
    toolbar->setSpacing(vertical);
    search = addSearchField(*toolbar, "Quellen suchen");
    categoryFilter = addFilterComboBox(*toolbar, "Kategorie");

    sourceTree = new QTreeWidget(this);
    sourceTree->setAccessibleName("Quellen");
    sourceTree->setHeaderHidden(true);
    sourceTree->setRootIsDecorated(false);
    sourceTree->setIndentation(0);
    sourceTree->setItemsExpandable(false);
    sourceTree->setExpandsOnDoubleClick(false);
    sourceTree->setFrameShape(QFrame::NoFrame);
    sourceTree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sourceTree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    sourceTree->setContextMenuPolicy(Qt::CustomContextMenu);
    sourceTree->setMouseTracking(true);
    sourceTree->viewport()->setAttribute(Qt::WA_Hover);
    sourceTree->setItemDelegate(new SourceCardDelegate(sourceTree));
    sourceTree->setStyleSheet("QTreeWidget { background: transparent; outline: 0; }");
    layout->addWidget(sourceTree);

    connect(search, &QLineEdit::textChanged, this, &SourceView::applyFilters);
    connect(categoryFilter, &QComboBox::currentIndexChanged, this, &SourceView::applyFilters);
    connect(sourceTree, &QTreeWidget::customContextMenuRequested,
            this, &SourceView::showContextMenu);

    connect(&apiClient, &ApiClient::sourcesReceived, this,
            [this](const std::vector<Source> &received) {
                sources = received;
                rebuildGroups();
            });
    connect(&apiClient, &ApiClient::sourcesChanged, this, [this] {
        this->apiClient.getSources();
    });
    connect(&apiClient, &ApiClient::sourceCategoriesReceived, this,
            [this](const std::vector<SourceCategory> &received) {
                categories = received;
                rebuildCategoryFilter();
                rebuildGroups();
            });
    connect(&apiClient, &ApiClient::sourceCategoriesChanged, this, [this] {
        this->apiClient.getSourceCategories();
    });
    rebuildCategoryFilter();
    apiClient.getSources();
    apiClient.getSourceCategories();
}

void SourceView::openCreateUrlDialog() {
    showSourceDialog(Source{});
}

void SourceView::openCreateDocumentDialog() {
    const QString file = showOpenFileDialog(this, "Dokument auswählen");
    if (!file.isEmpty()) {
        Source source;
        source.title = QFileInfo(file).completeBaseName();
        showSourceDialog(source, file);
    }
}

void SourceView::showSourceDialog(const Source &source, const QString &importFile) {
    const bool editing = source.id != 0;
    const bool addingUrl = !editing && importFile.isEmpty();
    QDialog dialog(this);
    if (editing) {
        dialog.setWindowTitle("Quelle bearbeiten");
    } else {
        dialog.setWindowTitle(addingUrl ? "URL-Quelle hinzufügen" : "Dokumentquelle hinzufügen");
    }

    auto *form = new QFormLayout(&dialog);
    QLineEdit *url = nullptr;
    if (addingUrl) {
        url = new QLineEdit(&dialog);
        form->addRow("URL", url);
    }
    auto *title = new QLineEdit(source.title, &dialog);
    form->addRow("Titel", title);
    auto *category = new QComboBox(&dialog);
    form->addRow("Kategorie", category);
    const auto populateCategories = [category, originalId = source.categoryId](
            const std::vector<SourceCategory> &available) {
        const QVariant selected = category->currentData();
        category->clear();
        category->addItem("Keine Kategorie", 0);
        for (const auto &item : available) {
            category->addItem(item.name, item.id);
        }
        category->setCurrentIndex(category->findData(selected.isValid() ? selected.toInt() : originalId.value_or(0)));
    };
    populateCategories(categories);
    connect(&apiClient, &ApiClient::sourceCategoriesReceived, &dialog, populateCategories);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Ok);
    save->setText(editing ? "Speichern" : "Hinzufügen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto updateSave = [save, url, title] {
        save->setEnabled(!title->text().trimmed().isEmpty() && (!url || !url->text().trimmed().isEmpty()));
    };
    connect(title, &QLineEdit::textChanged, &dialog, updateSave);
    if (url) {
        connect(url, &QLineEdit::textChanged, &dialog, updateSave);
    }
    updateSave();
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    if (url) {
        url->setFocus();
    } else {
        title->setFocus();
        title->selectAll();
    }
    if (execDialog(dialog) != QDialog::Accepted) {
        return;
    }

    auto categoryId = source.categoryId;
    if (category->currentIndex() >= 0) {
        const int selectedId = category->currentData().toInt();
        categoryId = selectedId == 0 ? std::nullopt : std::optional{selectedId};
    }
    if (editing) {
        apiClient.updateSource(source.id, title->text(), categoryId);
    } else if (addingUrl) {
        apiClient.createSource(url->text(), title->text(), categoryId);
    } else if (!apiClient.createDocumentSource(importFile, title->text(), categoryId)) {
        QMessageBox::warning(this, "Dokumentquelle", "Die Datei konnte nicht kopiert werden.");
    }
}

void SourceView::openCategoriesDialog() {
    QDialog dialog(this);
    dialog.setWindowTitle("Quellenkategorien verwalten");
    auto *layout = new QVBoxLayout(&dialog);
    auto *categoryList = new QListWidget(&dialog);
    categoryList->setAccessibleName("Quellenkategorien");
    categoryList->setStyleSheet(Theme::style(Theme::flatList));
    layout->addWidget(categoryList);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    auto *add = buttons->addButton("Erstellen", QDialogButtonBox::ActionRole);
    auto *rename = buttons->addButton("Umbenennen", QDialogButtonBox::ActionRole);
    auto *remove = buttons->addButton("Löschen", QDialogButtonBox::ActionRole);
    buttons->button(QDialogButtonBox::Close)->setText("Schließen");
    rename->setEnabled(false);
    remove->setEnabled(false);
    connect(categoryList, &QListWidget::currentItemChanged, &dialog,
            [rename, remove](const QListWidgetItem *item) {
                rename->setEnabled(item != nullptr);
                remove->setEnabled(item != nullptr);
            });

    const auto populateCategories = [categoryList, rename, remove](const std::vector<SourceCategory> &available) {
        const auto *selected = categoryList->currentItem();
        const int selectedId = selected ? selected->data(Qt::UserRole).toInt() : 0;
        categoryList->clear();
        rename->setEnabled(false);
        remove->setEnabled(false);
        for (const auto &category : available) {
            auto *item = new QListWidgetItem(category.name, categoryList);
            item->setData(Qt::UserRole, category.id);
            if (category.id == selectedId) {
                categoryList->setCurrentItem(item);
            }
        }
    };
    populateCategories(categories);
    connect(&apiClient, &ApiClient::sourceCategoriesReceived, &dialog, populateCategories);

    connect(add, &QPushButton::clicked, &dialog, [this, &dialog] {
        const auto name = showTextInputDialog(&dialog, "Quellenkategorie erstellen", "Name");
        if (name && !name->trimmed().isEmpty()) {
            apiClient.saveSourceCategory(0, *name);
        }
    });
    connect(rename, &QPushButton::clicked, &dialog, [this, &dialog, categoryList] {
        const auto *item = categoryList->currentItem();
        const int id = item->data(Qt::UserRole).toInt();
        const auto name = showTextInputDialog(&dialog, "Quellenkategorie umbenennen", "Name", "Speichern",
                                              item->text());
        if (name && !name->trimmed().isEmpty()) {
            apiClient.saveSourceCategory(id, *name);
        }
    });
    connect(remove, &QPushButton::clicked, &dialog, [this, &dialog, categoryList] {
        const auto *item = categoryList->currentItem();
        const int id = item->data(Qt::UserRole).toInt();
        if (QMessageBox::question(&dialog, "Quellenkategorie löschen",
                QString("Kategorie „%1“ löschen? Die zugeordneten Quellen bleiben ohne Kategorie erhalten.")
                    .arg(item->text()),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
            apiClient.deleteSourceCategory(id);
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    execDialog(dialog);
}

void SourceView::rebuildCategoryFilter() {
    const QSignalBlocker blocker(categoryFilter);
    const QVariant selectedCategory = categoryFilter->currentData();
    categoryFilter->clear();
    categoryFilter->addItem("Alle Kategorien", allCategories);
    categoryFilter->addItem("Keine Kategorie", 0);
    for (const auto &category : categories) {
        categoryFilter->addItem(category.name, category.id);
    }
    categoryFilter->setCurrentIndex(qMax(0, categoryFilter->findData(selectedCategory)));
}

void SourceView::rebuildGroups() {
    sourceTree->clear();
    const auto addGroup = [this](const int id, const QString &name) {
        auto *group = new QTreeWidgetItem(sourceTree, {name});
        group->setData(0, categoryIdRole, id);
        group->setFlags(Qt::ItemIsEnabled);
        return group;
    };
    QHash<int, QTreeWidgetItem *> groups;
    for (const auto &category : categories) {
        groups.insert(category.id, addGroup(category.id, category.name));
    }

    const QFileIconProvider fileIcons;
    QTreeWidgetItem *uncategorized = nullptr;
    for (int i = 0; i < static_cast<int>(sources.size()); ++i) {
        const Source &source = sources[i];
        auto *group = groups.value(source.categoryId.value_or(0), uncategorized);
        if (!group) {
            uncategorized = addGroup(0, "Keine Kategorie");
            group = uncategorized;
        }

        auto *item = new QTreeWidgetItem(group, {source.title});
        item->setData(0, sourceIndexRole, i);
        const QUrl target = source.targetUrl();
        const QString subtitle = source.filePath.isEmpty() ? target.host() : source.filePath;
        item->setData(0, subtitleRole, subtitle);
        item->setData(0, urlRole, target);
        item->setData(0, Qt::AccessibleDescriptionRole, subtitle);
        if (!source.filePath.isEmpty()) {
            item->setIcon(0, fileIcons.icon(QFileInfo(target.toLocalFile())));
        } else if (!source.favicon.isEmpty()) {
            QPixmap favicon;
            if (favicon.loadFromData(source.favicon)) {
                item->setIcon(0, QIcon(favicon));
            }
        }
    }
    for (int i = 0; i < sourceTree->topLevelItemCount(); ++i) {
        auto *spacer = new QTreeWidgetItem(sourceTree->topLevelItem(i));
        spacer->setFlags(Qt::NoItemFlags);
    }
    sourceTree->expandAll();
    applyFilters();
}

void SourceView::applyFilters() {
    const int categoryId = categoryFilter->currentData().toInt();
    const QString query = search->text().trimmed();
    for (int i = 0; i < sourceTree->topLevelItemCount(); ++i) {
        auto *group = sourceTree->topLevelItem(i);
        const bool matchesCategory = categoryId == allCategories || group->data(0, categoryIdRole).toInt() == categoryId;
        const bool matchesHeading = group->text(0).contains(query, Qt::CaseInsensitive);
        bool matchesGroup = matchesHeading;
        for (int row = 0; row < group->childCount() - 1; ++row) {
            auto *item = group->child(row);
            const bool matchesSearch = matchesHeading || item->text(0).contains(query, Qt::CaseInsensitive)
                || item->data(0, subtitleRole).toString().contains(query, Qt::CaseInsensitive);
            item->setHidden(!matchesSearch);
            matchesGroup |= matchesSearch;
        }
        group->setHidden(!matchesCategory || !matchesGroup);
    }
}

void SourceView::showContextMenu(const QPoint &position) {
    const QVariant sourceIndex = sourceTree->indexAt(position).data(sourceIndexRole);
    if (!sourceIndex.isValid()) {
        return;
    }
    const Source source = sources[sourceIndex.toInt()];
    QMenu menu(this);
    const bool isDocument = !source.filePath.isEmpty();
    const auto *open = menu.addAction(Icons::get(Icons::Open), isDocument ? "Dokument öffnen" : "Website öffnen");
    const auto *copy = isDocument ? nullptr : menu.addAction(Icons::get(Icons::Copy), "URL kopieren");
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    menu.addSeparator();
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Quelle löschen");
    const auto *selected = menu.exec(sourceTree->viewport()->mapToGlobal(position));
    if (!selected) {
        return;
    }
    if (selected == open) {
        QDesktopServices::openUrl(source.targetUrl());
    } else if (selected == copy) {
        QApplication::clipboard()->setText(source.url);
    } else if (selected == edit) {
        showSourceDialog(source);
    } else if (selected == remove && QMessageBox::question(
                   this, "Quelle löschen", "Diese Quelle löschen?",
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteSource(source);
    }
}
