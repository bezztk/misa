#include "ViewTemplate.h"

#include "ListUi.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QAction>
#include <QFrame>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QSizePolicy>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QToolButton *addToolbarButton(QHBoxLayout &layout, const QIcon &icon, const QString &label) {
    auto *button = new QToolButton(layout.parentWidget());
    const int size = Theme::metric("compactFieldHeight");
    button->setFixedSize(size, size);
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setIcon(icon);
    button->setIconSize(Theme::iconSize("iconStandard"));
    button->setToolTip(label);
    button->setAccessibleName(label);
    button->setFocusPolicy(Qt::StrongFocus);
    layout.addWidget(button);
    return button;
}

}

ViewTemplate::ViewTemplate(const QString &searchLabel, std::initializer_list<ToolbarAction> actions, QWidget *parent)
    : QWidget(parent), viewLayout(new QVBoxLayout(this)) {
    viewLayout->setContentsMargins(0, 0, 0, 0);
    viewLayout->setSpacing(0);

    if (searchLabel.isEmpty() && actions.size() == 0) {
        return;
    }

    auto *toolbar = new QFrame(this);
    toolbar->setObjectName("viewTemplateToolbar");
    toolbar->setStyleSheet(Theme::style(Theme::viewToolbar));
    toolbar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    viewLayout->addWidget(toolbar);

    auto *toolbarLayout = new QHBoxLayout(toolbar);
    const int horizontal = Theme::metric("spaceSm");
    const int spacing = Theme::metric("spaceXs");
    toolbarLayout->setContentsMargins(horizontal, spacing, horizontal, spacing);
    toolbarLayout->setSpacing(spacing);

    QMenu *menu = nullptr;
    for (const auto &action : actions) {
        if (action.placement == ToolbarAction::Placement::Direct) {
            auto *button = addToolbarButton(*toolbarLayout, action.icon, action.label);
            connect(button, &QToolButton::clicked, this, action.run);
            continue;
        }
        if (!menu) {
            menu = new QMenu(toolbar);
        }
        auto *item = menu->addAction(action.icon, action.label);
        connect(item, &QAction::triggered, this, action.run, Qt::QueuedConnection);
    }
    if (menu) {
        auto *button = addToolbarButton(*toolbarLayout, Icons::get(Icons::Options), "Weitere Aktionen");
        button->setPopupMode(QToolButton::InstantPopup);
        button->setMenu(menu);
    }

    toolbarLayout->addStretch(1);
    if (!searchLabel.isEmpty()) {
        searchField = addSearchField(*toolbarLayout, searchLabel);
        searchField->setStyleSheet({});
        searchField->setFixedHeight(Theme::metric("compactFieldHeight"));
        searchField->setMaximumWidth(280);
        searchField->addAction(Icons::get(Icons::Search, Theme::color("textSecondary")), QLineEdit::LeadingPosition);
        toolbarLayout->setStretchFactor(searchField, 2);
        connect(searchField, &QLineEdit::textChanged, this, &ViewTemplate::searchTextChanged);
    }
}

void ViewTemplate::addContentWidget(QWidget *widget) {
    viewLayout->addWidget(widget, 1);
}

QString ViewTemplate::searchText() const {
    return searchField ? searchField->text() : QString{};
}
