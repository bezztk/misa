#include "ViewTemplate.h"

#include "../api/ApiClient.h"
#include "ChipStyle.h"
#include "CollapsiblePanel.h"
#include "ContextMenuStyle.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "SidebarNavigation.h"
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

const QString &filterTagStates() {
    static const QString style = Theme::style(R"(
        QToolButton[tagChip="true"] { border: ${accentBorderWidth}px solid transparent; }
        QToolButton[tagChip="true"]:enabled:hover { border: ${accentBorderWidth}px solid ${borderControl}; }
        QToolButton[tagChip="true"]:focus {
            border: ${accentBorderWidth}px dashed ${borderFocus};
            color: %1;
        }
        QToolButton[tagChip="true"]:checked,
        QToolButton[tagChip="true"]:checked:focus,
        QToolButton[tagChip="true"]:enabled:checked:hover {
            border: ${accentBorderWidth}px solid ${accent};
            color: %1;
        }
    )");
    return style;
}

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
                                                   &PrimaryTagClassification::entityTypeId);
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
    container->setPalette(Theme::surfacePalette("surfacePanel"));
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
    }, this);
    bodyLayout->addWidget(panel);
    filterPanel = {panel, button};
    toolbar.addWidget(button);
}

void ViewTemplate::addTagFilters(ApiClient &apiClient, QWidget *viewFilters) {
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setPalette(Theme::surfacePalette("surfacePanel"));
    auto *content = new QWidget(scroll);
    tagFilterSections = new QVBoxLayout(content);
    tagFilterSections->setContentsMargins(0, 0, 0, 0);
    tagFilterSections->setSpacing(Theme::metric("spaceMd"));
    tagFilterSections->setAlignment(Qt::AlignTop);
    if (viewFilters) {
        tagFilterSections->addWidget(viewFilters);
    }
    scroll->setWidget(content);
    addFilterPanel(scroll);
    watchTagCatalog(apiClient);
    refreshTagFilters();
}

void ViewTemplate::setUsedFilterTags(const QSet<int> &usedTagIds) {
    if (usedFilterTags != usedTagIds) {
        usedFilterTags = usedTagIds;
        refreshTagFilters();
    }
}

void ViewTemplate::refreshTagFilters() {
    if (!tagFilterSections) {
        return;
    }
    delete tagFilterContent;
    tagFilterContent = nullptr;
    tagFilterGroups.clear();
    tagFilterRoots.clear();

    if (tagCatalog) {
        QSet<int> usedGroups;
        QHash<int, int> parentIds;
        for (const auto &tag : tagCatalog->tags) {
            parentIds.insert(tag.id, tag.parentId);
            if (tag.effectiveGroupId && usedFilterTags.contains(tag.id) && !primaryClassificationTagIds.contains(tag.id)) {
                usedGroups.insert(tag.effectiveGroupId);
            }
        }

        QHash<int, QList<const TagListItem *>> chipsByGroup;
        for (const auto &tag : tagCatalog->tags) {
            if (!tag.effectiveGroupId && usedFilterTags.contains(tag.id)) {
                chipsByGroup[0].append(&tag);
            } else if (usedGroups.contains(tag.effectiveGroupId)) {
                if (!tag.parentId) {
                    chipsByGroup[tag.effectiveGroupId].append(&tag);
                } else {
                    int rootId = tag.parentId;
                    while (const int parentId = parentIds.value(rootId)) {
                        rootId = parentId;
                    }
                    tagFilterRoots.insert(tag.id, rootId);
                }
            }
        }

        if (!chipsByGroup.isEmpty()) {
            const auto addDivider = [](QVBoxLayout &layout) {
                auto *line = new QFrame(layout.parentWidget());
                line->setFixedHeight(Theme::metric("borderWidth"));
                line->setStyleSheet(Theme::style("background: ${borderSubtle};"));
                layout.addWidget(line);
            };
            tagFilterContent = new QWidget(tagFilterSections->parentWidget());
            auto *sections = new QVBoxLayout(tagFilterContent);
            sections->setContentsMargins(0, 0, 0, 0);
            sections->setSpacing(Theme::metric("spaceMd"));
            if (tagFilterSections->count()) {
                addDivider(*sections);
            }

            const auto addChips = [&](const QList<const TagListItem *> &tags, const int groupId) {
                auto *row = new FlowLayout;
                for (const auto *tag : tags) {
                    auto *chip = new QToolButton(tagFilterContent);
                    chip->setProperty("tagChip", true);
                    const auto &color = tag->appearance.color;
                    chip->setStyleSheet(ChipStyle::tagButtonStyle(color)
                        + filterTagStates().arg(ChipStyle::tagForeground(color).name()));
                    chip->setText(ChipStyle::tagLabel(tag->name).replace(u'&', QStringLiteral("&&")));
                    chip->setIcon(tag->appearance.icon);
                    chip->setIconSize(Theme::iconSize("iconSmall"));
                    chip->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
                    chip->setAccessibleName(tag->name);
                    chip->setMinimumWidth(1);
                    chip->setCheckable(true);
                    chip->setChecked(selectedFilterTags.contains(tag->id));
                    chip->setFocusPolicy(Qt::StrongFocus);
                    row->addWidget(chip);
                    tagFilterGroups.insert(tag->id, groupId);
                    connect(chip, &QToolButton::toggled, this, [this, id = tag->id](const bool checked) {
                        if (checked) {
                            selectedFilterTags.insert(id);
                        } else {
                            selectedFilterTags.remove(id);
                        }
                        updateTagFilterSelection();
                    });
                }
                sections->addLayout(row);
            };

            const auto loose = chipsByGroup.constFind(0);
            if (loose != chipsByGroup.cend()) {
                addChips(loose.value(), 0);
                if (chipsByGroup.size() > 1) {
                    addDivider(*sections);
                }
            }
            for (const auto &group : tagCatalog->groups) {
                const auto tags = chipsByGroup.constFind(group.id);
                if (tags != chipsByGroup.cend()) {
                    auto *heading = new QLabel(group.name, tagFilterContent);
                    heading->setTextFormat(Qt::PlainText);
                    heading->setWordWrap(true);
                    heading->setProperty("formLabel", true);
                    sections->addWidget(heading);
                    addChips(tags.value(), group.id);
                }
            }
            tagFilterSections->addWidget(tagFilterContent);
        }
    }

    setFilterPanelAvailable(tagFilterSections->count() > 0);
    if (!selectedFilterTags.isEmpty()) {
        selectedFilterTags.removeIf([this](const int id) { return !tagFilterGroups.contains(id); });
        updateTagFilterSelection();
    }
}

void ViewTemplate::updateTagFilterSelection() {
    tagFilterClauses.clear();
    QHash<int, QSet<int>> groups;
    for (const int tagId : selectedFilterTags) {
        if (const int groupId = tagFilterGroups.value(tagId)) {
            groups[groupId].insert(tagId);
        } else {
            tagFilterClauses.push_back({tagId});
        }
    }
    for (auto &alternatives : groups) {
        tagFilterClauses.push_back(std::move(alternatives));
    }
    emit tagFiltersChanged();
}

bool ViewTemplate::matchesTagFilters(const AssignedTags &tags) const {
    return std::ranges::all_of(tagFilterClauses, [&](const QSet<int> &alternatives) {
        return std::ranges::any_of(tags, [&](const AssignedTag &tag) {
            return alternatives.contains(tagFilterRoots.value(tag.id, tag.id));
        });
    });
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
