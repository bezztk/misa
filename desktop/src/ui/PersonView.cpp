#include "PersonView.h"

#include "CommentUi.h"
#include "ListUi.h"
#include "PersonEditDialog.h"
#include "Theme.h"
#include "VersionHistoryDialog.h"
#include "resources/Icons.h"
#include "../api/ApiClient.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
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
        const auto text = QFontMetrics(font).elidedText(index.data().toString(), Qt::ElideRight, bounds.width());
        painter->drawText(bounds, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, text);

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
    categoryFilter = addFilterComboBox(*toolbar, "Kategorie");

    list = new QListWidget(this);
    list->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setMouseTracking(true);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    list->setItemDelegate(new PersonDelegate(list));
    layout->addWidget(list, 1);

    connect(search, &QLineEdit::textChanged, this, &PersonView::renderPersons);
    connect(categoryFilter, &QComboBox::currentIndexChanged, this, &PersonView::renderPersons);
    connect(list, &QListWidget::customContextMenuRequested, this, &PersonView::showPersonMenu);
    connect(list, &QListWidget::itemActivated, this, [this](const QListWidgetItem *item) {
        showPersonEditDialog(this, this->apiClient, personById(item->data(Qt::UserRole).toInt()));
    });
    connect(&apiClient, &ApiClient::metadataReceived, this, &PersonView::renderCategories);
    connect(&apiClient, &ApiClient::personsChanged, this, [&apiClient] { apiClient.getPersons(); });
    connect(&apiClient, &ApiClient::personsReceived, this, [this](const std::vector<Person> &received) {
        persons = received;
        std::ranges::sort(persons, [](const Person &left, const Person &right) {
            const int order = QString::localeAwareCompare(left.listName(), right.listName());
            return order == 0 ? left.id < right.id : order < 0;
        });
        renderPersons();
    });

    renderCategories();
    apiClient.getPersons();
}

void PersonView::renderCategories() {
    const QSignalBlocker blocker(categoryFilter);
    const int selectedId = categoryFilter->currentData().toInt();
    categoryFilter->clear();
    categoryFilter->addItem("Alle Kategorien", 0);
    for (const auto &category : apiClient.metadata().personCategories) {
        categoryFilter->addItem(category.name, category.id);
    }
    categoryFilter->setCurrentIndex(qMax(0, categoryFilter->findData(selectedId)));
    renderPersons();
}

void PersonView::renderPersons() {
    const int categoryId = categoryFilter->currentData().toInt();
    const QString query = search->text().trimmed();
    const auto *selected = list->currentItem();
    const int selectedId = personToShow.value_or(selected ? selected->data(Qt::UserRole).toInt() : 0);

    list->clear();
    for (const auto &person : persons) {
        const QString name = person.listName();
        if ((categoryId != 0 && categoryId != person.categoryId)
            || (!name.contains(query, Qt::CaseInsensitive) && !person.fullName().contains(query, Qt::CaseInsensitive))) {
            continue;
        }
        auto *item = new QListWidgetItem(name, list);
        item->setData(Qt::UserRole, person.id);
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
    const QSignalBlocker categoryBlocker(categoryFilter);
    search->clear();
    categoryFilter->setCurrentIndex(0);
    personToShow = id;
    renderPersons();
    list->setFocus();
}

const Person &PersonView::personById(const int id) const {
    return *std::ranges::find(persons, id, &Person::id);
}

void PersonView::openCreateDialog() {
    Person person;
    person.categoryId = categoryFilter->currentData().toInt();
    showPersonEditDialog(this, apiClient, std::move(person));
}

void PersonView::showPersonMenu(const QPoint &position) {
    const auto *item = list->itemAt(position);
    if (!item) {
        return;
    }
    Person person = personById(item->data(Qt::UserRole).toInt());

    QMenu menu(this);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *comments = menu.addAction(
        Icons::get(Icons::Comments),
        person.comments.empty() ? "Kommentare anzeigen"
            : QString("Kommentare anzeigen (%1)").arg(person.comments.size())
    );
    menu.addSeparator();
    const auto *history = menu.addAction(Icons::get(Icons::VersionHistory), "Versionshistorie");
    menu.addSeparator();
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");

    const auto *action = menu.exec(list->viewport()->mapToGlobal(position));
    if (action == edit) {
        showPersonEditDialog(this, apiClient, std::move(person));
    } else if (action == comments) {
        showCommentsDialog(this, apiClient, person.id, "Kommentare – " + person.listName(), person.comments);
        apiClient.getPersons();
    } else if (action == history) {
        showVersionHistoryDialog(this, apiClient, person.id, "Versionshistorie – " + person.listName());
    } else if (action == remove) {
        apiClient.deletePerson(person.id);
    }
}
