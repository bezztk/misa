#include "ViewTemplate.h"

#include "../api/ApiClient.h"
#include "ChipStyle.h"
#include "CollapsiblePanel.h"
#include "ContextMenuStyle.h"
#include "ListUi.h"
#include "SidebarNavigation.h"
#include "TagPicker.h"
#include "Theme.h"
#include "UiLocale.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QAbstractScrollArea>
#include <QAction>
#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>
#include <utility>

namespace {

constexpr int unclassifiedEntryId = -1;

class ViewContentArea final : public QWidget {
public:
    explicit ViewContentArea(QWidget *parent) : QWidget(parent) {
        setAttribute(Qt::WA_OpaquePaintEvent);
        // Scroll viewports and their content can inherit transparency over the fixed background.
        QPalette transparentPalette;
        transparentPalette.setColor(QPalette::Window, Qt::transparent);
        transparentPalette.setColor(QPalette::Base, Qt::transparent);
        setPalette(transparentPalette);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QLinearGradient background(0, 0, 0, height());
        background.setColorAt(0.0, Theme::color("surfaceWorkspaceTop"));
        background.setColorAt(1.0, Theme::color("surfaceWorkspace"));
        QPainter(this).fillRect(rect(), background);
    }
};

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

QToolButton *toolbarButton(QWidget *parent, const QString &label) {
    auto *button = new QToolButton(parent);
    const int size = Theme::metric("compactFieldHeight");
    button->setFixedSize(size, size);
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setIconSize(Theme::iconSize("iconStandard"));
    button->setToolTip(label);
    button->setAccessibleName(label);
    button->setFocusPolicy(Qt::StrongFocus);
    return button;
}

}

ViewTemplate::ViewTemplate(const QString &searchLabel, std::initializer_list<ToolbarAction> actions, QWidget *parent)
    : QWidget(parent), viewLayout(new QVBoxLayout(this)),
      bodyLayout(new QHBoxLayout), contentArea(new ViewContentArea(this)), contentLayout(new QVBoxLayout(contentArea)),
      statusLabel(new QLabel(contentArea)) {
    viewLayout->setContentsMargins(0, 0, 0, 0);
    viewLayout->setSpacing(0);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    statusLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    statusLabel->setTextFormat(Qt::PlainText);
    statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    setStatusPosition(statusPosition);
    statusLabel->hide();
    bodyLayout->addWidget(contentArea, 1);
    viewLayout->addLayout(bodyLayout, 1);

    for (const auto &action : actions) {
        addToolbarAction(action);
    }
    if (!searchLabel.isEmpty()) {
        auto &layout = ensureToolbar();
        searchField = addSearchField(layout, searchLabel);
        searchField->setProperty(toolbarSearchProperty, true);
        searchField->setStyleSheet({});
        searchField->setFixedHeight(Theme::metric("compactFieldHeight"));
        searchField->setMaximumWidth(280);
        searchField->addAction(Icons::get(Icons::Search, Theme::color("textDisabled")), QLineEdit::LeadingPosition);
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
        auto *button = toolbarButton(layout.parentWidget(), "Weitere Aktionen");
        button->setIcon(Icons::get(Icons::Options, Theme::color("textSecondary")));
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

QComboBox &ViewTemplate::addViewSelector(std::initializer_list<ViewOption> options) {
    auto &layout = ensureToolbar();
    viewSelector = new ViewSelector(layout.parentWidget());
    for (const auto &option : options) {
        viewSelector->addItem(option.icon, option.label);
    }
    layout.insertWidget(sidebar.button ? 1 : 0, viewSelector);
    return *viewSelector;
}

void ViewTemplate::addViewSelector(QStackedWidget &pages, std::initializer_list<ViewOption> options) {
    auto &selector = addViewSelector(options);
    selector.setCurrentIndex(pages.currentIndex());
    connect(&selector, &QComboBox::currentIndexChanged, &pages, &QStackedWidget::setCurrentIndex);
    connect(&pages, &QStackedWidget::currentChanged, &selector, &QComboBox::setCurrentIndex);
}

WorkspaceSplitter &ViewTemplate::ensureContentSplitter() {
    if (!contentSplitter) {
        contentSplitter = new WorkspaceSplitter(Qt::Horizontal, this);
        contentSplitter->setObjectName("viewTemplateContentSplitter");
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
    auto *container = new QFrame(this);
    container->setObjectName(initialWidth > 0 ? "viewTemplateResizableSidebar" : "viewTemplateSidebar");
    container->setPalette(Theme::surfacePalette("surfacePanel"));
    container->setStyleSheet(Theme::style(Theme::viewSidePanels));
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(widget);

    auto *navigation = qobject_cast<SidebarNavigation *>(widget);
    auto &toolbar = ensureToolbar();
    auto *button = toolbarButton(toolbar.parentWidget(), "Sidebar ausklappen");
    auto *panel = new CollapsiblePanel(*container, *button, {
        .side = CollapsiblePanel::Side::Left,
        .openLabel = "Sidebar ausklappen",
        .closeLabel = "Sidebar einklappen",
        .expandedWidth = initialWidth,
        .collapsedWidth = navigation ? Theme::metric("compactNavigationWidth") + Theme::metric("borderWidth") : 0,
    }, this);
    if (initialWidth > 0) {
        auto &splitter = ensureContentSplitter();
        const int position = splitter.indexOf(contentArea);
        splitter.insertWidget(position, panel);
        panel->attachToSplitter(splitter, *contentArea);
    } else {
        bodyLayout->insertWidget(0, panel);
    }
    if (navigation) {
        connect(panel, &CollapsiblePanel::compactChanged, navigation, &SidebarNavigation::setCompact);
        navigation->setCompact(panel->isCompact());
    }
    sidebar = {panel, button};
    toolbar.insertWidget(0, button);
}

void ViewTemplate::addSidebarNavigation(const QString &name) {
    sidebarNavigation = new SidebarNavigation(name, this);
    addSidebar(sidebarNavigation);
    connect(sidebarNavigation, &SidebarNavigation::entryChanged, this, &ViewTemplate::sidebarEntryChanged);
    connect(sidebarNavigation, &SidebarNavigation::entryMenuRequested, this, &ViewTemplate::sidebarEntryMenuRequested);
}

void ViewTemplate::addPrimaryClassificationSidebar(ApiClient &apiClient, const int entityTypeId, const QString &name,
                                                    const QString &allLabel, const QIcon &allIcon,
                                                    const QString &unclassifiedLabel) {
    addSidebarNavigation(name);
    setSidebarAvailable(false);
    primaryClassification = PrimaryClassificationSidebar{entityTypeId, {0, allLabel, allIcon}, unclassifiedLabel};
    watchTagCatalog(apiClient);
    if (tagCatalog) {
        refreshPrimaryClassification();
        refreshTagFilters();
    }
}

void ViewTemplate::watchTagCatalog(ApiClient &apiClient) {
    if (tagCatalogRevision) {
        return;
    }
    const auto refresh = [this, &apiClient] {
        const int revision = ++tagCatalogRevision;
        apiClient.getTagCatalog(*this, [this, revision](std::optional<TagCatalog> catalog) {
            if (revision != tagCatalogRevision || !catalog) {
                return;
            }
            std::ranges::stable_sort(catalog->tags, ChipStyle::tagDisplayOrder);
            std::ranges::stable_sort(catalog->groups, ChipStyle::tagDisplayOrder);
            tagCatalog = std::move(catalog);
            refreshPrimaryClassification();
            refreshTagFilters();
            emit tagCatalogUpdated(*tagCatalog);
        });
    };
    connect(&apiClient, &ApiClient::tagCatalogChanged, this, refresh);
    refresh();
}

void ViewTemplate::refreshPrimaryClassification() {
    if (!primaryClassification) {
        return;
    }
    const auto &classifications = tagCatalog->primaryClassifications;
    const auto classification = std::ranges::find(classifications, primaryClassification->entityTypeId,
                                                   &TagClassification::entityTypeId);
    std::vector<SidebarNavigation::Entry> entries;
    QSet<int> tagIds;
    if (classification != classifications.end() && classification->tagGroupId) {
        entries.push_back(primaryClassification->allEntry);
        if (!primaryClassification->unclassifiedLabel.isEmpty()) {
            entries.push_back({unclassifiedEntryId, primaryClassification->unclassifiedLabel, Icons::get(Icons::Octagon)});
        }
        for (const auto &tag : tagCatalog->tags) {
            if (tag.effectiveGroupId == classification->tagGroupId) {
                tagIds.insert(tag.id);
                entries.push_back({
                    .id = tag.id,
                    .label = tag.name,
                    .icon = tag.appearance.icon,
                    .keepIconColors = true
                });
            }
        }
    }

    const int previousId = sidebarNavigation->currentId();
    const bool unclassifiedFilterChanged =
        previousId == unclassifiedEntryId && tagIds != primaryClassificationTagIds;
    primaryClassificationTagIds.swap(tagIds);
    const bool wasEmpty = sidebarNavigation->count() == 0;
    setSidebarEntries(entries);
    if (wasEmpty && !entries.empty()) {
        setSidebarExpanded(true);
    }
    const int currentId = sidebarNavigation->currentId();
    if (previousId != currentId || unclassifiedFilterChanged) {
        emit sidebarEntryChanged(currentId);
    }
}

void ViewTemplate::setSidebarEntries(const std::vector<SidebarNavigation::Entry> &entries) {
    sidebarNavigation->setEntries(entries);
    setSidebarAvailable(!entries.empty());
}

void ViewTemplate::setSidebarEntryCount(const int id, const qint64 count) {
    sidebarNavigation->setEntryCount(id, count);
}

void ViewTemplate::selectSidebarEntry(const int id) {
    const QSignalBlocker blocker(sidebarNavigation);
    sidebarNavigation->selectEntry(id);
}

bool ViewTemplate::matchesPrimaryClassification(const AssignedTags &tags) const {
    const int tagId = sidebarNavigation ? sidebarNavigation->currentId() : 0;
    if (tagId == unclassifiedEntryId) {
        return std::ranges::none_of(tags, [this](const AssignedTag &tag) {
            return primaryClassificationTagIds.contains(tag.id);
        });
    }
    return !tagId || std::ranges::contains(tags, tagId, &AssignedTag::id);
}

void ViewTemplate::addDetailPanel(QWidget *widget, const int initialDetailPercent) {
    auto &toolbar = ensureToolbar();
    auto *button = toolbarButton(toolbar.parentWidget(), "Details ausklappen");
    auto *panel = new CollapsiblePanel(*widget, *button, {
        .side = CollapsiblePanel::Side::Right,
        .openLabel = "Details ausklappen",
        .closeLabel = "Details einklappen",
        .initialWidthPercent = initialDetailPercent,
    }, this);
    panel->setPalette(Theme::surfacePalette("surfacePanel"));
    panel->setAutoFillBackground(true);
    auto &splitter = ensureContentSplitter();
    splitter.addWidget(panel);
    splitter.setStretchFactor(splitter.indexOf(panel), 1);
    panel->attachToSplitter(splitter, *contentArea);
    detailPanel = {panel, button};
    const int buttonPosition = filterPanel.button ? toolbar.indexOf(filterPanel.button) : toolbar.count();
    toolbar.insertWidget(buttonPosition, button);
    connect(panel, &CollapsiblePanel::expandedChanged, this, &ViewTemplate::detailPanelToggled);
}

void ViewTemplate::addFilterPanel(QWidget *widget) {
    auto *container = new QFrame(this);
    container->setObjectName("viewTemplateFilterPanel");
    container->setAccessibleName("Filter");
    container->setPalette(Theme::surfacePalette("surfaceBase"));
    container->setStyleSheet(Theme::style(Theme::viewSidePanels));
    container->setMinimumWidth(224);
    auto *panelLayout = new QVBoxLayout(container);
    const int padding = Theme::metric("spaceMd");
    panelLayout->setContentsMargins(padding, padding, padding, padding);
    const bool expandsVertically = widget->sizePolicy().expandingDirections().testFlag(Qt::Vertical);
    panelLayout->addWidget(widget, 0, expandsVertically ? Qt::Alignment{} : Qt::Alignment(Qt::AlignTop));
    auto &toolbar = ensureToolbar();
    auto *button = toolbarButton(toolbar.parentWidget(), "Filter anzeigen");
    auto *panel = new CollapsiblePanel(*container, *button, {
        .side = CollapsiblePanel::Side::Right,
        .openLabel = "Filter anzeigen",
        .closeLabel = "Filter ausblenden",
        .openIcon = &Icons::Funnel,
        .closeIcon = &Icons::FunnelX,
        .expandedWidth = 448,
    }, this);
    bodyLayout->addWidget(panel);
    filterPanel = {panel, button};
    toolbar.addWidget(button);
}

void ViewTemplate::addTagFilters(ApiClient &apiClient, QWidget *viewFilters) {
    auto *scroll = createTagScrollArea(this);
    auto *content = new QWidget(scroll);
    auto *sections = new QVBoxLayout(content);
    sections->setContentsMargins(0, 0, 0, 0);
    sections->setSpacing(Theme::metric("spaceSm"));
    hasViewFilters = viewFilters != nullptr;
    if (viewFilters) {
        sections->addWidget(viewFilters);
    }
    tagFilterPicker = new TagPicker(TagPicker::Mode::Filter, content);
    sections->addWidget(tagFilterPicker);
    sections->addStretch(1);
    scroll->setWidget(content);
    addFilterPanel(scroll);
    connect(tagFilterPicker, &TagPicker::selectionChanged, this, [this] {
        updateTagFilterSelection();
        emit tagFiltersChanged();
    });
    watchTagCatalog(apiClient);
    refreshTagFilters();
}

void ViewTemplate::setTagFilterEntries(std::vector<QList<int>> tagIdsByEntry) {
    if (tagFilterEntries != tagIdsByEntry) {
        tagFilterEntries = std::move(tagIdsByEntry);
        refreshTagFilters();
    }
}

void ViewTemplate::clearTagFilters() {
    if (hasActiveTagFilters()) {
        refreshTagFilters(false);
    }
}

void ViewTemplate::refreshTagFilters(const bool keepSelection) {
    if (!tagFilterPicker) {
        return;
    }
    const auto selection = tagFilterPicker->selectedTagIds();
    tagFilterGroups.clear();
    tagFilterAncestors.clear();
    expandedTagFilterEntries.clear();
    tagFilterTotals.clear();

    std::vector<TagListItem> visibleTags;
    if (tagCatalog) {
        QHash<int, const TagListItem *> tagsById;
        for (const auto &tag : tagCatalog->tags) {
            tagsById.insert(tag.id, &tag);
        }
        for (const auto &tag : tagCatalog->tags) {
            auto &ancestors = tagFilterAncestors[tag.id];
            const auto *current = &tag;
            while (current && current->effectiveGroupId == tag.effectiveGroupId) {
                ancestors.append(current->id);
                current = tagsById.value(current->parentId);
            }
        }

        expandedTagFilterEntries.reserve(tagFilterEntries.size());
        for (const auto &entry : tagFilterEntries) {
            auto &expanded = expandedTagFilterEntries.emplace_back();
            for (const int tagId : entry) {
                if (const auto ancestors = tagFilterAncestors.constFind(tagId); ancestors != tagFilterAncestors.cend()) {
                    for (const int id : ancestors.value()) {
                        expanded.insert(id);
                    }
                }
            }
            for (const int id : expanded) {
                ++tagFilterTotals[id].usageCount;
            }
        }

        QSet<int> usedGroups;
        for (const auto &tag : tagCatalog->tags) {
            if (tag.effectiveGroupId && tagFilterTotals.contains(tag.id) && !primaryClassificationTagIds.contains(tag.id)) {
                usedGroups.insert(tag.effectiveGroupId);
            }
        }
        for (const auto &tag : tagCatalog->tags) {
            if (!primaryClassificationTagIds.contains(tag.id) &&
                (tag.effectiveGroupId ? usedGroups.contains(tag.effectiveGroupId) : tagFilterTotals.contains(tag.id))) {
                visibleTags.push_back(tag);
                tagFilterGroups.insert(tag.id, tag.effectiveGroupId);
            }
        }
        tagFilterPicker->setTags(visibleTags, tagCatalog->groups, keepSelection ? selection : QSet<int>{});
    }

    tagFilterPicker->setVisible(!visibleTags.empty());
    setFilterPanelAvailable(hasViewFilters || !visibleTags.empty());
    updateTagFilterSelection();
    if (!selection.isEmpty()) {
        emit tagFiltersChanged();
    }
}

void ViewTemplate::updateTagFilterSelection() {
    tagFilterClauses.clear();
    QHash<int, QSet<int>> groups;
    for (const int tagId : tagFilterPicker->selectedTagIds()) {
        if (const int groupId = tagFilterGroups.value(tagId)) {
            groups[groupId].insert(tagId);
        } else {
            tagFilterClauses.push_back({tagId});
        }
    }
    for (auto &alternatives : groups) {
        tagFilterClauses.push_back(std::move(alternatives));
    }

    auto counts = tagFilterTotals;
    if (!tagFilterClauses.empty()) {
        for (const auto &entry : expandedTagFilterEntries) {
            if (std::ranges::all_of(tagFilterClauses, [&](const QSet<int> &clause) { return entry.intersects(clause); })) {
                for (const int id : entry) {
                    ++counts[id].coOccurrenceCount;
                }
            }
        }
    }
    tagFilterPicker->setCounts(counts);
}

bool ViewTemplate::matchesTagFilters(const AssignedTags &tags) const {
    return std::ranges::all_of(tagFilterClauses, [&](const QSet<int> &alternatives) {
        return std::ranges::any_of(tags, [&](const AssignedTag &tag) {
            const auto ancestors = tagFilterAncestors.constFind(tag.id);
            return ancestors != tagFilterAncestors.cend() &&
                std::ranges::any_of(ancestors.value(), [&](const int id) { return alternatives.contains(id); });
        });
    });
}

std::vector<QList<int>> ViewTemplate::assignedTagFilterClauses() const {
    std::vector<QList<int>> clauses;
    clauses.reserve(tagFilterClauses.size());
    for (const auto &alternatives : tagFilterClauses) {
        auto &ids = clauses.emplace_back();
        for (auto tag = tagFilterAncestors.cbegin(); tag != tagFilterAncestors.cend(); ++tag) {
            if (std::ranges::any_of(tag.value(), [&](const int id) { return alternatives.contains(id); })) {
                ids.append(tag.key());
            }
        }
        std::ranges::sort(ids);
    }
    // The catalog and the selection use hashes, so compare requests in a stable order.
    std::ranges::sort(clauses, [](const auto &left, const auto &right) {
        return std::ranges::lexicographical_compare(left, right);
    });
    return clauses;
}

void ViewTemplate::addContentWidget(QWidget *widget, QAbstractScrollArea *statusArea) {
    contentLayout->addWidget(widget, 1);
    contentArea->installEventFilter(this);
    if (!statusArea) statusArea = qobject_cast<QAbstractScrollArea *>(widget);
    if (statusArea) setStatusScrollArea(*statusArea);
    statusLabel->raise();
}

bool ViewTemplate::eventFilter(QObject *watched, QEvent *event) {
    const auto type = event->type();
    if (type != QEvent::Resize && type != QEvent::Move && type != QEvent::Show && type != QEvent::Hide) {
        return QWidget::eventFilter(watched, event);
    }
    const bool watchesStatusArea = watched == contentArea || (statusScrollArea
        && (watched == statusScrollArea.data() || watched == statusScrollArea->viewport()));
    if (watchesStatusArea) updateStatusGeometry();
    return QWidget::eventFilter(watched, event);
}

void ViewTemplate::setStatusScrollArea(QAbstractScrollArea &area) {
    if (statusScrollArea.data() == &area) return;
    if (statusScrollArea) {
        statusScrollArea->removeEventFilter(this);
        statusScrollArea->viewport()->removeEventFilter(this);
    }
    statusScrollArea = &area;
    area.installEventFilter(this);
    area.viewport()->installEventFilter(this);
    updateStatusGeometry();
}

QRect ViewTemplate::statusScrollRect(const QAbstractScrollArea &area) {
    const QRect bounds = area.contentsRect();
    QRect rect = area.viewport()->geometry();
    rect.setLeft(bounds.left());
    rect.setRight(bounds.right());
    const auto *scrollBar = area.verticalScrollBar();
    if (scrollBar->isVisibleTo(&area)) {
        const int x = scrollBar->mapTo(&area, QPoint{}).x();
        if (area.isRightToLeft()) rect.setLeft(x + scrollBar->width());
        else rect.setRight(x - 1);
    }
    return rect;
}

void ViewTemplate::updateStatusGeometry() {
    if (statusLabel->text().isEmpty()) return;

    QRect anchorRect = contentArea->rect();
    if (statusScrollArea && statusScrollArea->isVisibleTo(contentArea)) {
        anchorRect = statusScrollRect(*statusScrollArea);
        anchorRect.moveTopLeft(statusScrollArea->mapTo(contentArea, anchorRect.topLeft()));
    }
    const bool atTop = statusPosition == StatusPosition::TopRight;
    const int rightInset = Theme::metric(atTop ? "spaceSm" : "spaceXs");
    const QRect area = anchorRect.intersected(contentArea->rect()).adjusted(0, 0, -rightInset, 0);
    if (area.isEmpty()) {
        statusLabel->setGeometry(QRect{});
        return;
    }
    const QSize size = statusLabel->sizeHint().boundedTo(area.size());
    const auto vertical = atTop ? Qt::AlignTop : Qt::AlignBottom;
    statusLabel->setGeometry(QStyle::alignedRect(Qt::LeftToRight, Qt::AlignRight | vertical, size, area));
}

void ViewTemplate::setStatusPosition(const StatusPosition position) {
    statusPosition = position;
    const bool atTop = position == StatusPosition::TopRight;
    const auto roundedEdge = atTop ? QStringLiteral("bottom") : QStringLiteral("top");
    const auto attachedEdge = atTop ? QStringLiteral("top") : QStringLiteral("bottom");
    const int borderWidth = Theme::metric("borderWidth") + 1;
    statusLabel->setStyleSheet(Theme::style(R"(
        background: ${surfacePanel};
        border: %1px solid ${borderSubtle};
        border-%3: none;
        border-%2-left-radius: ${radiusLg}px;
        border-%2-right-radius: ${radiusLg}px;
        color: ${textSecondary};
        font-size: ${fontCaption}px;
        padding: ${spaceXs}px ${spaceMd}px;
    )").arg(QString::number(borderWidth), roundedEdge, attachedEdge));
    updateStatusGeometry();
}

void ViewTemplate::setStatusText(const QString &text) {
    statusLabel->setText(text);
    updateStatusGeometry();
    statusLabel->setVisible(!text.isEmpty());
}

void ViewTemplate::setStatusCount(const qint64 count, const QString &singular, const QString &plural) {
    setStatusText(QStringLiteral("%1 %2").arg(germanUiLocale().toString(count), count == 1 ? singular : plural));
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
    if (panel.widget) panel.widget->setAvailable(available);
}

void ViewTemplate::setSidebarAvailable(const bool available) {
    setPanelAvailable(sidebar, available);
}

void ViewTemplate::setSidebarExpanded(const bool expanded) {
    if (sidebar.button) {
        sidebar.button->setChecked(expanded);
    }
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

bool ViewTemplate::isDetailPanelExpanded() const {
    return detailPanel.button && !detailPanel.button->isHidden() && detailPanel.button->isChecked();
}

void ViewTemplate::setFilterPanelAvailable(const bool available) {
    setPanelAvailable(filterPanel, available);
}

QString ViewTemplate::searchText() const {
    return searchField ? searchField->text() : QString{};
}
