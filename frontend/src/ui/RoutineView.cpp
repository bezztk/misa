#include "RoutineView.h"

#include "CommentUi.h"
#include "ContextMenuStyle.h"
#include "ListUi.h"
#include "RoutineDialog.h"
#include "Theme.h"
#include "VersionHistoryDialog.h"
#include "../api/ApiClient.h"

#include <QFontMetrics>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QVBoxLayout>

namespace {

class RoutineTitleDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return {0, 56};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        paintListItemState(*painter, option.rect, option);

        const int padding = Theme::metric("spaceXl");
        const QRect textRect = option.rect.adjusted(padding, 0, -padding, 0);
        QFont font = option.font;
        font.setPixelSize(Theme::metric("fontTitle"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(option.palette.text().color());
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
            QFontMetrics(font).elidedText(index.data().toString(), Qt::ElideRight, textRect.width()));
        if (index.row() + 1 < index.model()->rowCount()) {
            painter->setPen(Theme::color("borderSubtle"));
            painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
        }
        painter->restore();
    }
};

} // namespace

RoutineView::RoutineView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client), list(new QListWidget(this)) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    list->setAccessibleName("Routinen");
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setMouseTracking(true);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    list->setItemDelegate(new RoutineTitleDelegate(list));
    layout->addWidget(list);

    connect(list, &QListWidget::itemActivated, this, [this](const QListWidgetItem *item) {
        const Routine routine = routines[list->row(item)];
        showRoutineEditDialog(this, apiClient, routine);
    });
    connect(list, &QListWidget::customContextMenuRequested, this, &RoutineView::showRoutineMenu);
    connect(&apiClient, &ApiClient::routinesReceived, this, [this](const std::vector<Routine> &received) {
        routines = received;
        list->clear();
        for (const auto &routine : routines) {
            new QListWidgetItem(routine.settings.name, list);
        }
    });
    connect(&apiClient, &ApiClient::routineCreated, this, [this] { apiClient.getRoutines(); });
    connect(&apiClient, &ApiClient::routinesChanged, this, [this] { apiClient.getRoutines(); });
    apiClient.getRoutines();
}

void RoutineView::openCreateDialog(const std::optional<SystemRoutineType> &type) {
    if (const auto settings = showRoutineDialog(this, QDate::currentDate(), type)) {
        apiClient.createRoutine(*settings);
    }
}

void RoutineView::showRoutineMenu(const QPoint &position) {
    const auto *item = list->itemAt(position);
    if (!item) {
        return;
    }
    Routine routine = routines[list->row(item)];
    const QString &name = routine.settings.name;
    QMenu menu(this);
    const auto *edit = menu.addAction(QIcon(":/assets/icons/edit.png"), "Bearbeiten");
    const auto *comments = menu.addAction(QIcon(":/assets/icons/speech-bubble.png"), "Kommentare");
    const auto *history = menu.addAction(QIcon(":/assets/icons/version_history.png"), "Versionshistorie");
    menu.addSeparator();
    const auto *remove = menu.addAction(contextMenuDeleteIcon(), "Löschen");

    const auto *selected = menu.exec(list->viewport()->mapToGlobal(position));
    if (selected == edit) {
        showRoutineEditDialog(this, apiClient, routine);
    } else if (selected == comments) {
        showCommentsDialog(this, apiClient, routine.entityId, "Kommentare – " + name, routine.comments);
        apiClient.getRoutines();
    } else if (selected == history) {
        showVersionHistoryDialog(this, apiClient, routine.entityId, "Versionshistorie – " + name);
    } else if (selected == remove) {
        QMessageBox confirmation(QMessageBox::Warning, "Routine löschen",
            QString("„%1“ und alle zugehörigen Kalendereinträge einschließlich vergangener Termine löschen?").arg(name),
            QMessageBox::NoButton, this);
        auto *confirm = confirmation.addButton("Löschen", QMessageBox::DestructiveRole);
        auto *cancel = confirmation.addButton("Abbrechen", QMessageBox::RejectRole);
        confirmation.setDefaultButton(cancel);
        confirmation.exec();
        if (confirmation.clickedButton() == confirm) {
            apiClient.deleteRoutine(routine.id);
        }
    }
}
