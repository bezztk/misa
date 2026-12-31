#include "SourceView.h"
#include "resources/Icons.h"
#include "Theme.h"

#include "ChipStyle.h"
#include "DialogUtils.h"
#include "EntityContextMenu.h"
#include "ListUi.h"
#include "../api/ApiClient.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFormLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPersistentModelIndex>
#include <QPixmap>
#include <QPushButton>
#include <QScrollBar>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace {
constexpr int sourceEntityTypeId = 30;
constexpr int sourceIndexRole = Qt::UserRole;
constexpr int subtitleRole = Qt::UserRole + 1;
constexpr int urlRole = Qt::UserRole + 2;
constexpr int tagsRole = Qt::UserRole + 3;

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

        auto titleFont = option.font;
        titleFont.setPixelSize(Theme::metric("fontTitle"));
        titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        auto detailFont = option.font;
        detailFont.setPixelSize(Theme::metric("fontCaption"));
        detailFont.setWeight(Theme::fontWeight("fontWeightNormal"));
        const QFontMetrics titleMetrics(titleFont);
        const QFontMetrics detailMetrics(detailFont);
        const auto tags = index.data(tagsRole).value<ChipStyle::Chips>();
        const int gap = Theme::metric("spaceSm");
        const int reservedForTags = tags.isEmpty() ? 0
            : qMin(width / 2, ChipStyle::preferredWidth(tags, detailMetrics) + gap);
        const QString title = titleMetrics.elidedText(index.data().toString(), Qt::ElideRight, width - reservedForTags);
        const QRect titleRow(left, row.top() + 8, width, 22);
        painter->setFont(titleFont);
        painter->setPen(foreground);
        constexpr int textFlags = Qt::AlignVCenter | Qt::TextSingleLine;
        painter->drawText(titleRow, textFlags, title);

        painter->setFont(detailFont);
        const int tagsOffset = title.isEmpty() ? 0 : titleMetrics.horizontalAdvance(title) + gap;
        ChipStyle::paint(*painter, tags, detailMetrics, titleRow.adjusted(tagsOffset, 1, 0, -1));
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(QRect(left, row.top() + 30, width, 18), textFlags,
                          detailMetrics.elidedText(index.data(subtitleRole).toString(), Qt::ElideRight, width));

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
    static QRect openButtonRect(const QRect &row) {
        return {row.right() - 24 - 28 + 1, row.top() + 6, 28, 28};
    }

    QPersistentModelIndex pressedItem;
    const QIcon openIcon = Icons::get(Icons::Open);
};
}

SourceView::SourceView(ApiClient &apiClient, QWidget *parent)
    : ViewTemplate("Quellen suchen", {
          {"URL-Quelle hinzufügen", [this] { openCreateUrlDialog(); }, Icons::get(Icons::Link)},
          {"Dokumentquelle hinzufügen", [this] { openCreateDocumentDialog(); }, Icons::get(Icons::File)},
      }, parent),
      apiClient(apiClient) {
    sourceList = new QListWidget(this);
    sourceList->setAccessibleName("Quellen");
    sourceList->setFrameShape(QFrame::NoFrame);
    sourceList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    sourceList->setContextMenuPolicy(Qt::CustomContextMenu);
    sourceList->setMouseTracking(true);
    sourceList->viewport()->setAttribute(Qt::WA_Hover);
    sourceList->setItemDelegate(new SourceCardDelegate(sourceList));
    sourceList->setStyleSheet("QListWidget { background: transparent; outline: 0; }");
    addContentWidget(sourceList);

    connect(this, &ViewTemplate::searchTextChanged, this, &SourceView::applySearch);
    connect(this, &ViewTemplate::sidebarEntryChanged, this, [this] { applySearch(searchText()); });
    addPrimaryClassificationSidebar(apiClient, sourceEntityTypeId, "Quellen-Navigation",
                                    "Alle Quellen", Icons::get(Icons::Bookmark), "Ohne Klassifikation");
    addTagFilters(apiClient);
    connect(this, &ViewTemplate::tagFiltersChanged, this, [this] { applySearch(searchText()); });
    connect(sourceList, &QListWidget::customContextMenuRequested, this, &SourceView::showContextMenu);

    connect(&apiClient, &ApiClient::sourcesReceived, this,
            [this](const std::vector<Source> &received) {
                sources = received;
                rebuildList();
                setTagFilterEntries(sources, &Source::tags);
            });
    const auto reload = [this] { this->apiClient.getSources(); };
    connect(&apiClient, &ApiClient::sourcesChanged, this, reload);
    connect(&apiClient, &ApiClient::tagCatalogChanged, this, reload);
    connect(&apiClient, &ApiClient::entityTagsChanged, this, [this, reload](const int entityId) {
        if (std::ranges::any_of(sources, [entityId](const Source &source) { return source.entityId == entityId; })) {
            reload();
        }
    });
    reload();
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

    if (editing) {
        apiClient.updateSource(source.id, title->text());
    } else if (addingUrl) {
        apiClient.createSource(url->text(), title->text());
    } else if (!apiClient.createDocumentSource(importFile, title->text())) {
        QMessageBox::warning(this, "Dokumentquelle", "Die Datei konnte nicht kopiert werden.");
    }
}

void SourceView::rebuildList() {
    const int scrollPosition = sourceList->verticalScrollBar()->value();
    sourceList->clear();
    const QFileIconProvider fileIcons;
    for (int i = 0; i < static_cast<int>(sources.size()); ++i) {
        const Source &source = sources[i];
        auto *item = new QListWidgetItem(source.title, sourceList);
        item->setData(sourceIndexRole, i);
        const QUrl target = source.targetUrl();
        const QString subtitle = source.filePath.isEmpty() ? target.host() : source.filePath;
        item->setData(subtitleRole, subtitle);
        item->setData(urlRole, target);

        ChipStyle::Chips tags;
        QStringList labels{subtitle};
        for (const auto &tag : source.tags) {
            auto chip = ChipStyle::tag(tag);
            labels.append(chip.label);
            tags.append(std::move(chip));
        }
        item->setData(Qt::AccessibleDescriptionRole, labels.join(" · "));
        if (!tags.isEmpty()) {
            item->setData(tagsRole, QVariant::fromValue(tags));
            auto tooltip = (source.title + u'\n' + labels.join(u'\n')).toHtmlEscaped();
            tooltip.replace(u'\n', QStringLiteral("<br>"));
            item->setToolTip(QStringLiteral("<qt>%1</qt>").arg(tooltip));
        }

        if (!source.filePath.isEmpty()) {
            item->setIcon(fileIcons.icon(QFileInfo(target.toLocalFile())));
        } else if (!source.favicon.isEmpty()) {
            QPixmap favicon;
            if (favicon.loadFromData(source.favicon)) {
                item->setIcon(QIcon(favicon));
            }
        }
    }
    applySearch(searchText());
    sourceList->verticalScrollBar()->setValue(scrollPosition);
}

void SourceView::applySearch(const QString &text) {
    const QString query = text.trimmed();
    int shown = 0;
    for (int row = 0; row < sourceList->count(); ++row) {
        auto *item = sourceList->item(row);
        const auto &source = sources[item->data(sourceIndexRole).toInt()];
        const bool matchesSearch = item->text().contains(query, Qt::CaseInsensitive)
            || item->data(subtitleRole).toString().contains(query, Qt::CaseInsensitive);
        const bool matches = matchesSearch && matchesPrimaryClassification(source.tags) && matchesTagFilters(source.tags);
        item->setHidden(!matches);
        shown += matches;
    }
    setStatusCount(shown, "Quelle", "Quellen");
}

void SourceView::showContextMenu(const QPoint &position) {
    const auto *item = sourceList->itemAt(position);
    if (!item) {
        return;
    }
    const Source source = sources[item->data(sourceIndexRole).toInt()];
    const bool isDocument = !source.filePath.isEmpty();
    EntityContextMenu::Actions actions{
        .edit = [this, source] { showSourceDialog(source); },
        .remove = [this, source] {
            if (QMessageBox::question(this, "Quelle löschen", "Diese Quelle löschen?",
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                apiClient.deleteSource(source);
            }
        },
        .extra = {{
            Icons::get(Icons::Open), isDocument ? "Dokument öffnen" : "Website öffnen",
            [target = source.targetUrl()] { QDesktopServices::openUrl(target); }
        }}
    };
    if (!isDocument) {
        actions.extra.push_back({
            Icons::get(Icons::Copy), "URL kopieren",
            [url = source.url] { QApplication::clipboard()->setText(url); }
        });
    }
    EntityContextMenu::popup(*this, apiClient, sourceEntityTypeId, source.entityId,
                             sourceList->viewport()->mapToGlobal(position), std::move(actions));
}
