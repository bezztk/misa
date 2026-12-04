#include "TaskRelationRow.h"

#include "TaskLink.h"
#include "resources/Icons.h"

#include <QHBoxLayout>
#include <QLabel>

#include <algorithm>

namespace {
using Type = TaskRelationType;
using Appearance = Icons::Appearance;

struct Presentation {
    Type type;
    const char *label;
    Appearance appearance;
    Icons::Resource icon;
    const Icons::Resource *direction = nullptr;
};

constexpr Presentation presentations[]{
    {Type::PartOf, "Übergeordnet", Appearance::Hierarchy, Icons::HierarchyUp},
    {Type::Contains, "Untergeordnet", Appearance::Hierarchy, Icons::HierarchyDown},
    {Type::DependsOn, "Wird blockiert von", Appearance::Dependency, Icons::Blocked},
    {Type::Blocks, "Blockiert", Appearance::Dependency, Icons::Blocked},
    {Type::ShouldFollow, "Vorgänger", Appearance::PreferredOrder, Icons::ArrowLeft},
    {Type::ShouldPrecede, "Nachfolger", Appearance::PreferredOrder, Icons::ArrowRight},
    {Type::RelatesTo, "Verwandt mit", Appearance::Related, Icons::Link},
};
}

QWidget *createTaskRelationRow(ApiClient &apiClient, const Task &task, const TaskRelationType type,
                               const TaskRelationRowSize size, QWidget *parent) {
    const auto *presentation = std::ranges::find(presentations, type, &Presentation::type);
    if (presentation == std::end(presentations)) {
        return nullptr;
    }

    const bool compact = size == TaskRelationRowSize::Compact;
    const QColor color = Icons::appearanceColor(presentation->appearance);
    const QSize iconSize = Theme::iconSize(compact ? "iconSmall" : "iconAction");
    const int fontSize = Theme::metric(compact ? "fontCaption" : "fontTitle");
    const QString label = QString::fromUtf8(presentation->label) + ":";
    auto *row = new QWidget(parent);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceXs"));

    const auto makeIcon = [&](const Icons::Resource &resource) {
        auto *icon = new QLabel(row);
        icon->setPixmap(Icons::get(resource, color).pixmap(iconSize, row->devicePixelRatioF()));
        return icon;
    };
    if (presentation->direction) {
        auto *iconGroup = new QHBoxLayout;
        iconGroup->setSpacing(Theme::metric("spaceTight"));
        iconGroup->addWidget(makeIcon(*presentation->direction));
        iconGroup->addWidget(makeIcon(presentation->icon));
        layout->addLayout(iconGroup);
    } else {
        layout->addWidget(makeIcon(presentation->icon));
    }

    auto *relationLabel = new QLabel(label, row);
    relationLabel->setStyleSheet(QStringLiteral("color: %1; font-size: %2px;").arg(color.name()).arg(fontSize));
    layout->addWidget(relationLabel);
    layout->addWidget(new TaskLink(apiClient, task, row));
    layout->addStretch();
    row->setAccessibleDescription(label + " " + task.name);
    return row;
}
