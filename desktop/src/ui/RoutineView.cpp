#include "RoutineView.h"
#include "resources/Icons.h"

#include "CommentUi.h"
#include "DialogUtils.h"
#include "EntryLink.h"
#include "ListUi.h"
#include "RoutineDialog.h"
#include "Theme.h"
#include "UiLocale.h"
#include "VersionHistoryDialog.h"
#include "../api/ApiClient.h"

#include <QDialog>
#include <QDialogButtonBox>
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

void showRoutineManagementDialog(QWidget *parent, ApiClient &apiClient) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Routinen verwalten");
    dialog.setWindowIcon(Icons::get(Icons::Routine));
    dialog.resize(560, 440);
    auto *layout = new QVBoxLayout(&dialog);

    const auto createRoutine = [&dialog, &apiClient](const std::optional<SystemRoutineType> &type) {
        if (const auto settings = showRoutineDialog(&dialog, apiClient, QDate::currentDate(), type)) {
            apiClient.createRoutine(*settings);
        }
    };
    auto *createButton = new QPushButton(Icons::get(Icons::Add), "Routine erstellen", &dialog);
    createButton->setAutoDefault(false);
    auto *createMenu = new QMenu(createButton);
    createButton->setMenu(createMenu);
    createMenu->addAction("Standardroutine erstellen", &dialog, [createRoutine] {
        createRoutine(std::nullopt);
    });
    auto *systemRoutineMenu = createMenu->addMenu("Systemroutine erstellen");
    systemRoutineMenu->addAction("Systemroutinen werden geladen …")->setEnabled(false);
    QObject::connect(createMenu, &QMenu::aboutToShow, &apiClient, &ApiClient::getSystemRoutineTypes);
    QObject::connect(&apiClient, &ApiClient::systemRoutineTypesReceived, &dialog,
        [&dialog, systemRoutineMenu, createRoutine](const std::vector<SystemRoutineType> &types) {
            systemRoutineMenu->clear();
            for (const auto &type : types) {
                const QString label = type.isCreated ? type.name + " · Bereits eingerichtet" : type.name;
                auto *action = systemRoutineMenu->addAction(label, &dialog, [createRoutine, type] {
                    createRoutine(type);
                });
                action->setEnabled(!type.isCreated);
            }
            if (types.empty()) {
                systemRoutineMenu->addAction("Keine Systemroutine verfügbar")->setEnabled(false);
            }
        });
    layout->addWidget(createButton, 0, Qt::AlignLeft);

    auto *list = new QListWidget(&dialog);
    list->setAccessibleName("Routinen");
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setMouseTracking(true);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    list->setItemDelegate(new RoutineListDelegate(list));
    layout->addWidget(list, 1);

    std::vector<Routine> routines;
    QObject::connect(list, &QListWidget::itemActivated, &dialog, [&](const QListWidgetItem *item) {
        const Routine selected = routines[list->row(item)];
        showRoutineEditDialog(&dialog, apiClient, selected);
    });
    QObject::connect(list, &QListWidget::customContextMenuRequested, &dialog, [&](const QPoint &position) {
        if (const auto *item = list->itemAt(position)) {
            showRoutineMenu(&dialog, apiClient, routines[list->row(item)], list->viewport()->mapToGlobal(position));
        }
    });
    QObject::connect(&apiClient, &ApiClient::routinesReceived, &dialog, [&](const std::vector<Routine> &received) {
        routines = received;
        list->clear();
        for (const auto &routine : routines) {
            const QString type = routine.settings.flexiblePeriod.isEmpty() ? "Fest" : "Flexibel";
            const QString next = routine.nextScheduledAt.isValid()
                ? "Nächste Ausführung " + germanUiLocale().toString(routine.nextScheduledAt.toLocalTime(), "ddd, dd.MM.yyyy, HH:mm")
                : "Keine geplante Ausführung";
            const QString details = type + " · " + (routine.settings.isActive ? next : "Inaktiv");
            const QString count = QString::number(routine.pastExecutionCount);
            auto *item = new QListWidgetItem(routine.settings.name, list);
            item->setData(routineDetailsRole, details);
            item->setData(routinePastCountRole, count);
            item->setData(Qt::AccessibleDescriptionRole, details + " · Bisherige Ausführungen " + count);
        }
    });
    const auto reload = [&apiClient] { apiClient.getRoutines(); };
    QObject::connect(&apiClient, &ApiClient::routineCreated, &dialog, reload);
    QObject::connect(&apiClient, &ApiClient::routinesChanged, &dialog, reload);
    QObject::connect(&apiClient, &ApiClient::routineExecutionsGenerated, &dialog, reload);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->button(QDialogButtonBox::Close)->setText("Schließen");
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    prepareDialog(dialog);
    list->setFocus();
    apiClient.getRoutines();
    dialog.exec();
}

void showRoutineMenu(QWidget *parent, ApiClient &apiClient, Routine routine, const QPoint &position) {
    const QString &name = routine.settings.name;
    QMenu menu(parent);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *feature = routine.settings.systemRoutineTypeKey.isEmpty()
        ? nullptr : menu.addAction(routine.settings.workoutPlanId ? "Trainingsplan öffnen" : "Verknüpfte Funktion öffnen");
    const auto *comments = menu.addAction(Icons::get(Icons::Comments), "Kommentare");
    const auto *history = menu.addAction(Icons::get(Icons::VersionHistory), "Versionshistorie");
    menu.addSeparator();
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Löschen");

    const auto *selected = menu.exec(position);
    if (!selected) {
        return;
    }
    if (selected == edit) {
        showRoutineEditDialog(parent, apiClient, routine);
    } else if (selected == feature) {
        EntryLink::closeParentDialogs(parent);
        emit apiClient.routineFeatureRequested(routine.settings.systemRoutineTypeKey, routine.settings.workoutPlanId);
    } else if (selected == comments) {
        showCommentsDialog(parent, apiClient, routine.entityId, "Kommentare – " + name, routine.comments);
        apiClient.getRoutines();
    } else if (selected == history) {
        showVersionHistoryDialog(parent, apiClient, routine.entityId, "Versionshistorie – " + name);
    } else if (selected == remove) {
        QMessageBox confirmation(QMessageBox::Warning, "Routine löschen",
            QString("„%1“ mit allen Aufgaben, Terminen und der Ausführungshistorie löschen?").arg(name),
            QMessageBox::NoButton, parent);
        auto *confirm = confirmation.addButton("Löschen", QMessageBox::DestructiveRole);
        auto *cancel = confirmation.addButton("Abbrechen", QMessageBox::RejectRole);
        confirmation.setDefaultButton(cancel);
        confirmation.exec();
        if (confirmation.clickedButton() == confirm) {
            apiClient.deleteRoutine(routine.id);
        }
    }
}
