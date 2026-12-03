#include "RoutineView.h"
#include "WorkspaceManager.h"
#include "resources/Icons.h"

#include "CommentUi.h"
#include "ListUi.h"
#include "RoutineDialog.h"
#include "Theme.h"
#include "UiLocale.h"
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

constexpr int routineDetailsRole = Qt::UserRole;
constexpr int routinePastCountRole = Qt::UserRole + 1;

class RoutineListDelegate final : public QStyledItemDelegate {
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
        const QRect bounds = option.rect.adjusted(padding, 0, -padding, 0);
        const QString count = index.data(routinePastCountRole).toString();
        QFont font = option.font;
        font.setPixelSize(Theme::metric("fontTitle"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(option.palette.text().color());
        const QFontMetrics titleMetrics(font);
        const int countWidth = titleMetrics.horizontalAdvance(count);
        painter->drawText(bounds, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, count);

        const int textWidth = qMax(0, bounds.width() - countWidth - Theme::metric("spaceLg"));
        QFont detailFont = option.font;
        detailFont.setPixelSize(Theme::metric("fontCaption"));
        const QFontMetrics detailMetrics(detailFont);
        const int gap = Theme::metric("spaceXs");
        const int top = bounds.y() + (bounds.height() - titleMetrics.height() - detailMetrics.height() - gap) / 2;
        const QRect titleRect(bounds.x(), top, textWidth, titleMetrics.height());
        const QRect detailsRect(bounds.x(), top + titleMetrics.height() + gap, textWidth, detailMetrics.height());
        const int textFlags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine;
        painter->drawText(titleRect, textFlags,
            titleMetrics.elidedText(index.data().toString(), Qt::ElideRight, textWidth));
        painter->setFont(detailFont);
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(detailsRect, textFlags,
            detailMetrics.elidedText(index.data(routineDetailsRole).toString(), Qt::ElideRight, textWidth));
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
    list->setItemDelegate(new RoutineListDelegate(list));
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
            const QString type = routine.settings.systemRoutineTypeKey.isEmpty() ? "Standardroutine" : "Systemroutine";
            const QString next = routine.nextScheduledAt.isValid()
                ? "Nächste Ausführung " + germanUiLocale().toString(routine.nextScheduledAt.toLocalTime(), "ddd, dd.MM.yyyy, HH:mm")
                : "Keine geplante Ausführung";
            const QString details = type + " · " + next;
            const QString count = QString::number(routine.pastExecutionCount);
            auto *item = new QListWidgetItem(routine.settings.name, list);
            item->setData(routineDetailsRole, details);
            item->setData(routinePastCountRole, count);
            item->setData(Qt::AccessibleDescriptionRole, details + " · Bisherige Ausführungen " + count);
        }
    });
    connect(&apiClient, &ApiClient::routineCreated, this, [this] { apiClient.getRoutines(); });
    connect(&apiClient, &ApiClient::routinesChanged, this, [this] { apiClient.getRoutines(); });
    connect(&apiClient, &ApiClient::routineExecutionsGenerated, this, [this] { apiClient.getRoutines(); });
}

void RoutineView::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (!WorkspaceManager::isTransferringView(this)) {
        apiClient.getRoutines();
    }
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
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *comments = menu.addAction(Icons::get(Icons::Comments), "Kommentare");
    const auto *history = menu.addAction(Icons::get(Icons::VersionHistory), "Versionshistorie");
    menu.addSeparator();
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");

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
