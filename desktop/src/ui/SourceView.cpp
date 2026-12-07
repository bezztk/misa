#include "SourceView.h"
#include "resources/Icons.h"
#include "Theme.h"

#include "DialogUtils.h"
#include "ListUi.h"
#include "../api/ApiClient.h"

#include <algorithm>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFormLayout>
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
#include <QUrl>
#include <QVBoxLayout>

namespace {
constexpr int allCategories = -1;
constexpr int subtitleRole = Qt::UserRole + 1;
constexpr int urlRole = Qt::UserRole + 2;

class SourceCardDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return {0, 58};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const QRect row = option.rect;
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
    auto *manageCategories = new QPushButton("Kategorien verwalten", this);
    toolbar->addWidget(manageCategories);

    list = new QListWidget(this);
    list->setAccessibleName("Quellen");
    list->setFrameShape(QFrame::NoFrame);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    list->setMouseTracking(true);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setItemDelegate(new SourceCardDelegate(list));
    list->setStyleSheet(Theme::style(Theme::flatList));
    layout->addWidget(list);

    connect(search, &QLineEdit::textChanged, this, &SourceView::applyFilters);
    connect(categoryFilter, &QComboBox::currentIndexChanged, this, &SourceView::applyFilters);
    connect(manageCategories, &QPushButton::clicked, this, &SourceView::openCategoriesDialog);
    connect(list, &QListWidget::customContextMenuRequested,
            this, &SourceView::showContextMenu);

    connect(&apiClient, &ApiClient::sourcesReceived, this,
            [this](const std::vector<Source> &received) {
                sources = received;
                rebuildList();
            });
    connect(&apiClient, &ApiClient::sourcesChanged, this, [this] {
        this->apiClient.getSources();
    });
    connect(&apiClient, &ApiClient::sourceCategoriesReceived, this,
            [this](const std::vector<SourceCategory> &received) {
                categories = received;
                rebuildCategoryFilter();
                rebuildList();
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

void SourceView::rebuildList() {
    const QFileIconProvider fileIcons;
    list->clear();
    for (const Source &source : sources) {
        auto *item = new QListWidgetItem(source.title, list);
        const QUrl target = source.targetUrl();
        QString subtitle = source.filePath.isEmpty() ? target.host() : source.filePath;
        const auto category = std::ranges::find(categories, source.categoryId.value_or(0), &SourceCategory::id);
        if (category != categories.end()) {
            subtitle += " · " + category->name;
        }
        item->setData(subtitleRole, subtitle);
        item->setData(urlRole, target);
        item->setData(Qt::AccessibleDescriptionRole, subtitle);
        if (!source.filePath.isEmpty()) {
            item->setIcon(fileIcons.icon(QFileInfo(target.toLocalFile())));
        } else if (!source.favicon.isEmpty()) {
            QPixmap favicon;
            if (favicon.loadFromData(source.favicon)) {
                item->setIcon(QIcon(favicon));
            }
        }
    }
    applyFilters();
}

void SourceView::applyFilters() {
    const int categoryId = categoryFilter->currentData().toInt();
    const QString query = search->text().trimmed();
    for (int row = 0; row < list->count(); ++row) {
        auto *item = list->item(row);
        const bool matchesCategory = categoryId == allCategories || sources[row].categoryId.value_or(0) == categoryId;
        const bool matchesSearch = item->text().contains(query, Qt::CaseInsensitive)
            || item->data(subtitleRole).toString().contains(query, Qt::CaseInsensitive);
        item->setHidden(!matchesCategory || !matchesSearch);
    }
}

void SourceView::showContextMenu(const QPoint &position) {
    const QModelIndex index = list->indexAt(position);
    if (!index.isValid()) {
        return;
    }
    const Source source = sources[index.row()];
    QMenu menu(this);
    const bool isDocument = !source.filePath.isEmpty();
    const auto *open = menu.addAction(Icons::get(Icons::Open), isDocument ? "Dokument öffnen" : "Website öffnen");
    const auto *copy = isDocument ? nullptr : menu.addAction(Icons::get(Icons::Copy), "URL kopieren");
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    menu.addSeparator();
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Quelle löschen");
    const auto *selected = menu.exec(list->viewport()->mapToGlobal(position));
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
