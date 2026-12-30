#include "ViewTemplate.h"

#include "ContextMenuStyle.h"
#include "ListUi.h"
#include "SidebarNavigation.h"
#include "Theme.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QAction>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QStyleOptionComboBox>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

class ViewSelector final : public QComboBox {
public:
    explicit ViewSelector(QWidget *parent) : QComboBox(parent) {
        setProperty(viewSelectorProperty, true);
        setAccessibleName("Ansicht auswählen");
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        setFixedHeight(Theme::metric("compactFieldHeight"));
        setIconSize(Theme::iconSize("iconStandard"));
        connect(this, &QComboBox::currentIndexChanged, this, [this] { updateGeometry(); });
    }

    QSize sizeHint() const override {
        ensurePolished();
        QStyleOptionComboBox option;
        initStyleOption(&option);
        const int iconWidth = option.currentIcon.isNull() ? 0 : iconSize().width() + Theme::metric("spaceXs");
        const QSize contents(option.fontMetrics.horizontalAdvance(option.currentText) + iconWidth,
                             option.fontMetrics.height());
        return style()->sizeFromContents(QStyle::CT_ComboBox, &option, contents, this);
    }

    QSize minimumSizeHint() const override { return sizeHint(); }
};

QToolButton *toolbarButton(QWidget *parent, const Icons::Resource &icon, const QString &label) {
    auto *button = new QToolButton(parent);
    const int size = Theme::metric("compactFieldHeight");
    button->setFixedSize(size, size);
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setIcon(Icons::get(icon, Theme::color("textSecondary")));
    button->setIconSize(Theme::iconSize("iconStandard"));
    button->setToolTip(label);
    button->setAccessibleName(label);
    button->setFocusPolicy(Qt::StrongFocus);
    return button;
}

}

ViewTemplate::ViewTemplate(const QString &searchLabel, std::initializer_list<ToolbarAction> actions, QWidget *parent)
    : QWidget(parent), viewLayout(new QVBoxLayout(this)),
      bodyLayout(new QHBoxLayout), contentArea(new QWidget(this)), contentLayout(new QVBoxLayout(contentArea)) {
    viewLayout->setContentsMargins(0, 0, 0, 0);
    viewLayout->setSpacing(0);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    bodyLayout->addWidget(contentArea, 1);
    viewLayout->addLayout(bodyLayout, 1);

    for (const auto &action : actions) {
        addToolbarAction(action);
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
        auto *button = toolbarButton(layout.parentWidget(), Icons::Options, "Weitere Aktionen");
        button->setPopupMode(QToolButton::InstantPopup);
        actionsMenu = new QMenu(button);
        button->setMenu(actionsMenu);
        const int position = (sidebar.button ? 1 : 0) + (viewSelector ? 1 : 0);
        layout.insertWidget(position, button);
    }
    actionsMenu->addAction(&action);
}

void ViewTemplate::addToolbarAction(const ToolbarAction &action) {
    auto *item = new QAction(action.icon, action.label, this);
    connect(item, &QAction::triggered, this, action.run, Qt::QueuedConnection);
    addToolbarAction(*item);
}

void ViewTemplate::addViewSelector(QStackedWidget &pages, std::initializer_list<ViewOption> options) {
    auto &layout = ensureToolbar();
    viewSelector = new ViewSelector(layout.parentWidget());
    for (const auto &option : options) {
        viewSelector->addItem(option.icon, option.label);
    }
    viewSelector->setCurrentIndex(pages.currentIndex());
    connect(viewSelector, &QComboBox::currentIndexChanged, &pages, &QStackedWidget::setCurrentIndex);
    connect(&pages, &QStackedWidget::currentChanged, viewSelector, &QComboBox::setCurrentIndex);
    layout.insertWidget(sidebar.button ? 1 : 0, viewSelector);
}

ViewTemplate::Panel ViewTemplate::addPanelToggle(QWidget *widget, const Icons::Resource &icon, const QString &showLabel,
                                                const QString &hideLabel, const bool expanded,
                                                const bool keepVisibleWhenCollapsed) {
    auto &layout = ensureToolbar();
    auto *button = toolbarButton(layout.parentWidget(), icon, expanded ? hideLabel : showLabel);
    button->setCheckable(true);
    button->setChecked(expanded);
    widget->setVisible(expanded || keepVisibleWhenCollapsed);
    connect(button, &QToolButton::toggled, widget,
            [button, widget, showLabel, hideLabel, keepVisibleWhenCollapsed](const bool open) {
        widget->setVisible(!button->isHidden() && (open || keepVisibleWhenCollapsed));
        const QString &label = open ? hideLabel : showLabel;
        button->setToolTip(label);
        button->setAccessibleName(label);
    });
    return {widget, button, keepVisibleWhenCollapsed};
}

WorkspaceSplitter &ViewTemplate::ensureContentSplitter() {
    if (!contentSplitter) {
        contentSplitter = new WorkspaceSplitter(Qt::Horizontal, this);
        contentSplitter->setOpaqueResize(true);
        const int position = bodyLayout->indexOf(contentArea);
        bodyLayout->removeWidget(contentArea);
        bodyLayout->insertWidget(position, contentSplitter, 1);
        contentSplitter->addWidget(contentArea);
        contentSplitter->setStretchFactor(0, 1);
    }
    return *contentSplitter;
}

void ViewTemplate::addSidebar(QWidget *widget, const int initialWidth) {
    auto *panel = new QFrame(this);
    panel->setObjectName(initialWidth > 0 ? "viewTemplateResizableSidebar" : "viewTemplateSidebar");
    panel->setStyleSheet(Theme::style(Theme::viewSidePanels));
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(widget);
    if (initialWidth > 0) {
        auto &splitter = ensureContentSplitter();
        const int position = splitter.indexOf(contentArea);
        auto sizes = splitter.sizes();
        sizes[position] = qMax(initialWidth, sizes[position] - initialWidth);
        sizes.insert(position, initialWidth);
        splitter.insertWidget(position, panel);
        splitter.setSizes(sizes);
    } else {
        panel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        bodyLayout->insertWidget(0, panel);
    }

    auto *navigation = qobject_cast<SidebarNavigation *>(widget);
    sidebar = addPanelToggle(panel, Icons::Sidebar, "Sidebar ausklappen", "Sidebar einklappen", true,
                             navigation != nullptr);
    if (navigation) {
        connect(sidebar.button, &QToolButton::toggled, navigation, [navigation](const bool open) {
            navigation->setCompact(!open);
        });
    }
    toolbarLayout->insertWidget(0, sidebar.button);
}

void ViewTemplate::addDetailPanel(QWidget *widget, const int initialDetailPercent) {
    auto &splitter = ensureContentSplitter();
    splitter.addWidget(widget);
    splitter.setStretchFactor(splitter.indexOf(widget), 1);

    detailPanel = addPanelToggle(widget, Icons::Sidebar, "Details ausklappen", "Details einklappen", false);
    const int buttonPosition = filterPanel.button ? toolbarLayout->indexOf(filterPanel.button) : toolbarLayout->count();
    toolbarLayout->insertWidget(buttonPosition, detailPanel.button);
    if (initialDetailPercent > 0) {
        connect(detailPanel.button, &QToolButton::toggled, &splitter, [this, widget, initialDetailPercent] {
            const int contentIndex = contentSplitter->indexOf(contentArea);
            const int detailIndex = contentSplitter->indexOf(widget);
            auto sizes = contentSplitter->sizes();
            const int width = sizes[contentIndex] + sizes[detailIndex];
            const int detailWidth = width * initialDetailPercent / 100;
            sizes[contentIndex] = width - detailWidth;
            sizes[detailIndex] = detailWidth;
            contentSplitter->setSizes(sizes);
        }, Qt::SingleShotConnection);
    }
    connect(detailPanel.button, &QToolButton::toggled, this, &ViewTemplate::detailPanelToggled);
}

void ViewTemplate::addFilterPanel(QWidget *widget) {
    auto *panel = new QFrame(this);
    panel->setObjectName("viewTemplateFilterPanel");
    panel->setAccessibleName("Filter");
    panel->setStyleSheet(Theme::style(Theme::viewSidePanels));
    panel->setMinimumWidth(224);
    panel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    auto *panelLayout = new QVBoxLayout(panel);
    const int padding = Theme::metric("spaceMd");
    panelLayout->setContentsMargins(padding, padding, padding, padding);
    const bool expandsVertically = widget->sizePolicy().expandingDirections().testFlag(Qt::Vertical);
    panelLayout->addWidget(widget, 0, expandsVertically ? Qt::Alignment{} : Qt::Alignment(Qt::AlignTop));
    bodyLayout->addWidget(panel);

    filterPanel = addPanelToggle(panel, Icons::Filter, "Filter anzeigen", "Filter ausblenden", false);
    toolbarLayout->addWidget(filterPanel.button);
}

void ViewTemplate::addContentWidget(QWidget *widget) {
    contentLayout->addWidget(widget, 1);
}

void ViewTemplate::clearSearch() {
    if (searchField) {
        searchField->clear();
    }
}

void ViewTemplate::restoreSearch(const QString &label, const QString &text) {
    if (searchField) {
        const QSignalBlocker blocker(this);
        searchField->setPlaceholderText(label);
        searchField->setAccessibleName(label);
        searchField->setText(text);
    }
}

void ViewTemplate::setSearchVisible(const bool visible) {
    if (searchField) {
        searchField->setVisible(visible);
    }
}

void ViewTemplate::setPanelAvailable(const Panel &panel, const bool available) {
    if (panel.button) {
        panel.button->setVisible(available);
        panel.widget->setVisible(available && (panel.button->isChecked() || panel.keepVisibleWhenCollapsed));
    }
}

void ViewTemplate::setSidebarAvailable(const bool available) {
    setPanelAvailable(sidebar, available);
}

void ViewTemplate::setDetailPanelAvailable(const bool available) {
    setPanelAvailable(detailPanel, available);
}

void ViewTemplate::setDetailPanelEnabled(const bool enabled) {
    if (detailPanel.button) {
        detailPanel.button->setEnabled(enabled);
    }
}

void ViewTemplate::setDetailPanelExpanded(const bool expanded) {
    if (detailPanel.button) {
        detailPanel.button->setChecked(expanded);
    }
}

void ViewTemplate::setFilterPanelAvailable(const bool available) {
    setPanelAvailable(filterPanel, available);
}

QString ViewTemplate::searchText() const {
    return searchField ? searchField->text() : QString{};
}
