#include "DomainNodeLink.h"

#include "../api/ApiClient.h"
#include "CommentUi.h"
#include "DomainNodeDialogs.h"
#include "EntryLink.h"
#include "ExpansionButton.h"
#include "PursuitUi.h"
#include "TaskLink.h"
#include "Theme.h"
#include "VersionHistoryDialog.h"
#include "resources/Icons.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QVBoxLayout>

namespace {

void openDomainNode(QWidget *source, ApiClient &apiClient, const int id, const QString &title) {
    EntryLink::closeParentDialogs(source);
    emit apiClient.domainNodeOpenRequested(id, title);
}

EntryLink *createDomainNodeEntryLink(ApiClient &apiClient, const int id, const QString &title,
                                    const EntryLink::Presentation presentation, QWidget *parent) {
    auto *link = new EntryLink(Icons::get(Icons::QuillPen), title, presentation, parent);
    QObject::connect(link, &QPushButton::clicked, link, [link, &apiClient, id, title] {
        openDomainNode(link, apiClient, id, title);
    });
    return link;
}

void showDomainNodeMenu(QWidget *parent, ApiClient &apiClient, DomainNode node, const QPoint &position) {
    const QPointer<QWidget> owner(parent);
    QMenu menu;
    const auto *open = menu.addAction(Icons::get(Icons::QuillPen), "Knowledge Node öffnen");
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bearbeiten");
    const auto *pursuit = menu.addAction(Icons::get(Icons::Pursuit), "Bestrebung bearbeiten");
    const auto *comments = menu.addAction(Icons::get(Icons::Comments), "Kommentare anzeigen");
    const auto *history = menu.addAction(Icons::get(Icons::VersionHistory), "Versionshistorie");

    const auto *selected = menu.exec(position);
    if (!selected || !owner) {
        return;
    }
    if (selected == open) {
        openDomainNode(owner, apiClient, node.id, node.name);
    } else if (selected == edit) {
        showDomainNodeEditDialog(owner, apiClient, node);
    } else if (selected == pursuit) {
        showPursuitDialog(owner, apiClient, node.id, node.pursuit);
    } else if (selected == comments) {
        showCommentsDialog(owner, apiClient, node.id, "Kommentare – " + node.name, node.comments);
        apiClient.getDomainTree();
    } else if (selected == history) {
        showVersionHistoryDialog(owner, apiClient, node.id, "Versionshistorie – " + node.name);
    }
}

QString pursuitTooltip(const std::vector<PursuitGoalDisplay> &pursuits) {
    const QString completedColor = Theme::color("statusCompleted").name();
    const QString targetColor = Theme::color("pursuitTarget").name();
    const QString currentColor = Theme::color("textSecondary").name();
    const QString mutedColor = Theme::color("textDisabled").name();
    const auto cell = [](const QString &text, const QString &color) {
        return QStringLiteral("<td style='color:%1'><nobr>%2</nobr></td>").arg(color, text.toHtmlEscaped());
    };
    QString tooltip = QStringLiteral("<table cellspacing='%1' style='font-size:%2'>")
        .arg(Theme::metric("spaceXs")).arg(Theme::metric("fontCaption"));
    for (const auto &pursuit : pursuits) {
        tooltip += QStringLiteral("<tr>");
        tooltip += pursuit.reached ? cell(QStringLiteral("✓"), completedColor) : QStringLiteral("<td></td>");
        tooltip += cell(pursuit.label, mutedColor);
        if (pursuit.reached) {
            tooltip += QStringLiteral("<td colspan='3' style='color:%1'><nobr>%2</nobr></td>")
                .arg(completedColor, pursuit.target.toHtmlEscaped());
        } else {
            tooltip += cell(pursuit.current, currentColor);
            tooltip += cell(QStringLiteral("→"), mutedColor);
            tooltip += cell(pursuit.target, targetColor);
        }
        tooltip += QStringLiteral("</tr>");
    }
    return tooltip + QStringLiteral("</table>");
}

QLabel *createPursuitProgress(const std::vector<PursuitGoalDisplay> &pursuits, QWidget *parent) {
    const auto reached = std::ranges::count(pursuits, true, &PursuitGoalDisplay::reached);
    const auto total = std::ssize(pursuits);
    auto *progress = new QLabel(QStringLiteral("%1/%2").arg(reached).arg(total), parent);
    progress->setProperty("completed", reached == total);
    progress->setAlignment(Qt::AlignCenter);
    progress->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    progress->setAccessibleName(QStringLiteral("%1 von %2 Bestrebungen erfüllt").arg(reached).arg(total));
    progress->setToolTip(pursuitTooltip(pursuits));
    static const QString style = Theme::style(R"(
        QLabel {
            color: ${pursuitTarget};
            font-size: ${fontCaption}px;
            font-weight: ${fontWeightEmphasis};
            padding: 0 ${spaceXs}px;
        }
        QLabel[completed="true"] { color: ${statusCompleted}; }
    )");
    progress->setStyleSheet(style);
    return progress;
}

}

EntryLink *DomainNodeLink::createInline(ApiClient &apiClient, const int id, const QString &title, QWidget *parent) {
    return createDomainNodeEntryLink(apiClient, id, title, EntryLink::Presentation::Compact, parent);
}

DomainNodeLink::DomainNodeLink(ApiClient &apiClient, const DomainNode &node, const std::vector<const Task *> &tasks,
                               const bool expanded, QWidget *parent)
    : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *header = new QHBoxLayout;
    header->setSpacing(0);
    layout->addLayout(header);

    auto *link = createDomainNodeEntryLink(apiClient, node.id, node.name, EntryLink::Presentation::Row, this);
    header->addWidget(link, 1);
    connect(link, &EntryLink::menuRequested, this, [this, &apiClient, node](const QPoint &position) {
        showDomainNodeMenu(window(), apiClient, node, position);
    });

    const auto pursuits = pursuitGoalValues(node, apiClient.metadata());
    if (!pursuits.empty()) {
        header->addWidget(createPursuitProgress(pursuits, this));
    }

    if (!tasks.empty()) {
        auto *toggle = new ExpansionButton(node.name, expanded, this);
        header->insertWidget(0, toggle);
        auto *taskSection = new QWidget(this);
        auto *taskLayout = new QVBoxLayout(taskSection);
        taskLayout->setContentsMargins(0, 0, 0, 0);
        taskLayout->setSpacing(0);
        for (const Task *task : tasks) {
            taskLayout->addWidget(new TaskLink(apiClient, *task, taskSection, EntryLink::Presentation::IndentedRow));
        }
        layout->addWidget(taskSection);
        taskSection->setVisible(expanded);
        connect(toggle, &QToolButton::toggled, taskSection, &QWidget::setVisible);
        connect(toggle, &QToolButton::toggled, this, &DomainNodeLink::expandedChanged);
    }
}
