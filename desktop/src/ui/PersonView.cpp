#include "PersonView.h"

#include "ChipStyle.h"
#include "CommentUi.h"
#include "EntityContextMenu.h"
#include "ListUi.h"
#include "PersonEditDialog.h"
#include "Theme.h"
#include "VersionHistoryDialog.h"
#include "resources/Icons.h"
#include "../api/ApiClient.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int personEntityTypeId = 13;
constexpr int tagsRole = Qt::UserRole + 1;

class PersonDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return {0, 56};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        paintListItemState(*painter, option.rect, option);

        QFont font = option.font;
        font.setPixelSize(Theme::metric("fontBody"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(option.palette.text().color());
        const int inset = Theme::metric("spaceXl");
        const QRect bounds = option.rect.adjusted(inset, 0, -inset, 0);
        const QFontMetrics nameMetrics(font);
        auto tagFont = option.font;
        tagFont.setPixelSize(Theme::metric("fontCaption"));
        const QFontMetrics tagMetrics(tagFont);
        const auto tags = index.data(tagsRole).value<ChipStyle::Chips>();
        const int gap = Theme::metric("spaceSm");
        const int width = qMax(0, bounds.width());
        const int reservedForTags = tags.isEmpty() ? 0 : qMin(width / 2, ChipStyle::preferredWidth(tags, tagMetrics) + gap);
        const auto text = nameMetrics.elidedText(index.data().toString(), Qt::ElideRight, width - reservedForTags);
        painter->drawText(bounds, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, text);

        if (!tags.isEmpty()) {
            const int offset = text.isEmpty() ? 0 : nameMetrics.horizontalAdvance(text) + gap;
            const int height = Theme::metric("ratingBadgeHeight");
            const QRect tagBounds(bounds.left() + offset, bounds.top() + (bounds.height() - height) / 2,
                                  width - offset, height);
            painter->setFont(tagFont);
            ChipStyle::paint(*painter, tags, tagMetrics, tagBounds);
        }

        if (index.row() + 1 < index.model()->rowCount()) {
            painter->setPen(Theme::color("borderSubtle"));
            painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
        }
        painter->restore();
    }
};
}

PersonView::PersonView(ApiClient &apiClient, QWidget *parent) : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *toolbar = new QHBoxLayout;
    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
    toolbar->setContentsMargins(horizontal, vertical, horizontal, vertical);
    toolbar->setSpacing(vertical);
    layout->addLayout(toolbar);
    search = addSearchField(*toolbar, "Personen suchen");

    list = new QListWidget(this);
    list->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setMouseTracking(true);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    list->setItemDelegate(new PersonDelegate(list));
    layout->addWidget(list, 1);

    connect(search, &QLineEdit::textChanged, this, &PersonView::renderPersons);
    connect(list, &QListWidget::customContextMenuRequested, this, &PersonView::showPersonMenu);
    connect(list, &QListWidget::itemActivated, this, [this](const QListWidgetItem *item) {
        showPersonEditDialog(this, this->apiClient, personById(item->data(Qt::UserRole).toInt()));
    });
    const auto reload = [this] { this->apiClient.getPersons(); };
    connect(&apiClient, &ApiClient::personsChanged, this, reload);
    connect(&apiClient, &ApiClient::systemTagTypesChanged, this, reload);
    connect(&apiClient, &ApiClient::entityTagsChanged, this, [this, reload](const int entityId) {
        if (std::ranges::contains(persons, entityId, &Person::id)) {
            reload();
        }
    });
    connect(&apiClient, &ApiClient::personsReceived, this, [this](const std::vector<Person> &received) {
        persons = received;
        std::ranges::sort(persons, [](const Person &left, const Person &right) {
            const int order = QString::localeAwareCompare(left.listName(), right.listName());
            return order == 0 ? left.id < right.id : order < 0;
        });
        renderPersons();
    });

    reload();
}

void PersonView::renderPersons() {
    const QString query = search->text().trimmed();
    const auto *selected = list->currentItem();
    const int selectedId = personToShow.value_or(selected ? selected->data(Qt::UserRole).toInt() : 0);

    list->clear();
    for (const auto &person : persons) {
        const QString name = person.listName();
        if (!name.contains(query, Qt::CaseInsensitive) && !person.fullName().contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        auto *item = new QListWidgetItem(name, list);
        item->setData(Qt::UserRole, person.id);
        if (!person.tags.isEmpty()) {
            ChipStyle::Chips tags;
            QStringList labels;
            for (const auto &tag : person.tags) {
                auto chip = ChipStyle::tag(tag);
                labels.append(chip.label);
                tags.append(std::move(chip));
            }
            item->setData(tagsRole, QVariant::fromValue(tags));
            item->setData(Qt::AccessibleDescriptionRole, labels.join(" · "));
            auto tooltip = (name + u'\n' + labels.join(u'\n')).toHtmlEscaped();
            tooltip.replace(u'\n', QStringLiteral("<br>"));
            item->setToolTip(QStringLiteral("<qt>%1</qt>").arg(tooltip));
        }
        if (person.id == selectedId) {
            list->setCurrentItem(item);
            if (personToShow) {
                list->scrollToItem(item);
                personToShow.reset();
            }
        }
    }
}

void PersonView::showPerson(const int id) {
    const QSignalBlocker searchBlocker(search);
    search->clear();
    personToShow = id;
    renderPersons();
    list->setFocus();
}

const Person &PersonView::personById(const int id) const {
    return *std::ranges::find(persons, id, &Person::id);
}

void PersonView::openCreateDialog() {
    showPersonEditDialog(this, apiClient, {});
}

void PersonView::showPersonMenu(const QPoint &position) {
    const auto *item = list->itemAt(position);
    if (!item) {
        return;
    }
    const int entityId = item->data(Qt::UserRole).toInt();
    const Person &person = personById(entityId);
    const QString name = person.listName();
    EntityContextMenu::popup(*this, apiClient, personEntityTypeId, entityId, list->viewport()->mapToGlobal(position), {
        .edit = [this, person] { showPersonEditDialog(this, apiClient, person); },
        .remove = [this, entityId] { apiClient.deletePerson(entityId); },
        .extra = {
            {Icons::get(Icons::Comments), person.comments.empty() ? "Kommentare anzeigen"
                : QString("Kommentare anzeigen (%1)").arg(person.comments.size()),
             [this, entityId, name, comments = person.comments]() mutable {
                 showCommentsDialog(this, apiClient, entityId, "Kommentare – " + name, comments);
                 apiClient.getPersons();
             }},
            {Icons::get(Icons::VersionHistory), "Versionshistorie", [this, entityId, name] {
                showVersionHistoryDialog(this, apiClient, entityId, "Versionshistorie – " + name);
            }}
        }
    });
}
