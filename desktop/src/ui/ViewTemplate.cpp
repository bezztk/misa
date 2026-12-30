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

QToolButton *toolbarButton(QWidget *parent, const QIcon &icon, const QString &label) {
    auto *button = new QToolButton(parent);
    const int size = Theme::metric("compactFieldHeight");
    button->setFixedSize(size, size);
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setIcon(icon);
    button->setIconSize(Theme::iconSize("iconStandard"));
    button->setToolTip(label);
    button->setAccessibleName(label);
    button->setFocusPolicy(Qt::StrongFocus);
    return button;
}

}

ViewTemplate::ViewTemplate(const QString &searchLabel, std::initializer_list<ToolbarAction> actions, QWidget *parent)
    : QWidget(parent), viewLayout(new QVBoxLayout(this)),
      bodyLayout(new QHBoxLayout), contentLayout(new QVBoxLayout) {
    viewLayout->setContentsMargins(0, 0, 0, 0);
    viewLayout->setSpacing(0);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    bodyLayout->addLayout(contentLayout, 1);
    viewLayout->addLayout(bodyLayout, 1);

    for (const auto &action : actions) {
        auto *item = new QAction(action.icon, action.label, this);
        connect(item, &QAction::triggered, this, action.run, Qt::QueuedConnection);
        addToolbarAction(*item);
    }
    if (!searchLabel.isEmpty()) {
        auto &layout = ensureToolbar();
        searchField = addSearchField(layout, searchLabel);
        searchField->setStyleSheet({});
        searchField->setFixedHeight(Theme::metric("compactFieldHeight"));
        searchField->setMaximumWidth(280);
        searchField->addAction(Icons::get(Icons::Search, Theme::color("textSecondary")), QLineEdit::LeadingPosition);
        layout.setStretchFactor(searchField, 2);
        connect(searchField, &QLineEdit::textChanged, this, &ViewTemplate::searchTextChanged);
    }
}

QHBoxLayout &ViewTemplate::ensureToolbar() {
    if (!toolbarLayout) {
        auto *toolbar = new QFrame(this);
        toolbar->setObjectName("viewTemplateToolbar");
        toolbar->setStyleSheet(Theme::style(Theme::viewToolbar));
        toolbar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        viewLayout->insertWidget(0, toolbar);

        toolbarLayout = new QHBoxLayout(toolbar);
        const int horizontal = Theme::metric("spaceSm");
        const int spacing = Theme::metric("spaceXs");
        toolbarLayout->setContentsMargins(horizontal, spacing, horizontal, spacing);
        toolbarLayout->setSpacing(spacing);
        toolbarLayout->addStretch(1);
    }
    return *toolbarLayout;
}

void ViewTemplate::addToolbarAction(QAction &action) {
    if (!actionsMenu) {
        auto &layout = ensureToolbar();
        auto *button = toolbarButton(layout.parentWidget(), Icons::get(Icons::Options), "Weitere Aktionen");
        button->setPopupMode(QToolButton::InstantPopup);
        actionsMenu = new QMenu(button);
        button->setMenu(actionsMenu);
        layout.insertWidget(0, button);
    }
    actionsMenu->addAction(&action);
}

void ViewTemplate::addFilterPanel(QWidget *widget) {
    auto *panel = new QFrame(this);
    panel->setObjectName("viewTemplateFilterPanel");
    panel->setAccessibleName("Filter");
    panel->setStyleSheet(Theme::style(Theme::viewFilterPanel));
    panel->setMinimumWidth(224);
    panel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    auto *panelLayout = new QVBoxLayout(panel);
    const int padding = Theme::metric("spaceMd");
    panelLayout->setContentsMargins(padding, padding, padding, padding);
    panelLayout->addWidget(widget, 0, Qt::AlignTop);
    panel->hide();
    bodyLayout->addWidget(panel);

    auto &layout = ensureToolbar();
    auto *button = toolbarButton(layout.parentWidget(), Icons::get(Icons::Filter), "Filter anzeigen");
    button->setCheckable(true);
    layout.addWidget(button);
    connect(button, &QToolButton::toggled, panel, [button, panel](const bool open) {
        panel->setVisible(open);
        const QString label = open ? "Filter ausblenden" : "Filter anzeigen";
        button->setToolTip(label);
        button->setAccessibleName(label);
    });
}

void ViewTemplate::addContentWidget(QWidget *widget) {
    contentLayout->addWidget(widget, 1);
}

void ViewTemplate::clearSearch() {
    if (searchField) {
        searchField->clear();
    }
}

QString ViewTemplate::searchText() const {
    return searchField ? searchField->text() : QString{};
}
