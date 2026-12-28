#include "LanguageView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "Theme.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHash>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStringList>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

namespace {
constexpr int NewMeaning = -1;
constexpr int UseMoreOften = 2;
constexpr int UseLessOften = 3;
constexpr int AvoidUsage = 4;
constexpr int PreferredGroupWidth = 340;
constexpr int IdRole = Qt::UserRole + 1;

enum NavigationItemType {
    AllExpressionsItem = QTreeWidgetItem::UserType,
    UnassignedItem,
    ContextsHeadingItem,
    ContextItem,
    MeaningItem
};

QIcon usageIcon(const int id) {
    switch (id) {
        case UseMoreOften: return Icons::get(Icons::HierarchyUp, Theme::color("textSecondary"));
        case UseLessOften: return Icons::get(Icons::HierarchyDown, Theme::color("textSecondary"));
        case AvoidUsage: return Icons::get(Icons::Blocked, Theme::color("textSecondary"));
        default: return {};
    }
}

QLabel *languageLabel(const QString &text, QWidget *parent, const char *size = "fontBody",
                      const char *color = "textPrimary") {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::NoTextInteraction);
    label->setWordWrap(true);
    QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    label->setSizePolicy(policy);
    auto font = label->font();
    font.setPixelSize(Theme::metric(size));
    label->setFont(font);
    label->setStyleSheet(QString("color: %1;").arg(Theme::value(color)));
    return label;
}

QString optionName(const std::vector<LanguageOption> &options, const int id) {
    const auto option = std::ranges::find(options, id, &LanguageOption::id);
    return option == options.end() ? QString{} : option->name;
}

void addOptions(QComboBox &combo, const std::vector<LanguageOption> &options) {
    for (const auto &option : options) {
        combo.addItem(option.name, option.id);
    }
}

void addContexts(QComboBox &combo, const LanguageData &data) {
    for (const auto &context : data.contexts) {
        combo.addItem(context.name, context.id);
    }
}

void addMeanings(QComboBox &combo, const LanguageData &data) {
    for (const auto &context : data.contexts) {
        for (const auto &meaning : data.meanings) {
            if (meaning.contextId == context.id) {
                combo.addItem(QString("%1 / %2").arg(context.name, meaning.title), meaning.id);
            }
        }
    }
}

void updateFilter(QComboBox &combo, const QString &all, const std::vector<LanguageOption> &options) {
    const QSignalBlocker block(&combo);
    const int selected = combo.currentData().toInt();
    combo.clear();
    combo.addItem(all, 0);
    addOptions(combo, options);
    combo.setCurrentIndex(std::max(0, combo.findData(selected)));
}

class ExpressionRow final : public QFrame {
public:
    ExpressionRow(const Expression &expression, const QString &goal, std::function<void()> edit, QWidget *parent)
        : QFrame(parent), edit(std::move(edit)) {
        setObjectName("languageExpressionRow");
        setFocusPolicy(Qt::StrongFocus);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setStyleSheet(Theme::style(R"(
            QFrame#languageExpressionRow:hover { background: ${stateHover}; }
            QFrame#languageExpressionRow:focus { background: ${stateSelected}; }
        )"));
        setAccessibleName(expression.englishVariant.isEmpty()
            ? expression.content : QString("%1, %2").arg(expression.content, expression.englishVariant));

        const int inset = Theme::metric("spaceXs");
        const int iconSize = Theme::metric("fontCaption");
        auto *layout = new QHBoxLayout(this);
        layout->setSizeConstraint(QLayout::SetNoConstraint);
        layout->setContentsMargins(inset, Theme::metric("spaceTight"), inset, Theme::metric("spaceTight"));
        layout->setSpacing(inset);

        auto *icon = new QLabel(this);
        icon->setAttribute(Qt::WA_TransparentForMouseEvents);
        icon->setFixedWidth(iconSize);
        const auto indicator = usageIcon(expression.usageGoalId);
        if (!indicator.isNull()) {
            icon->setPixmap(indicator.pixmap(QSize(iconSize, iconSize), devicePixelRatioF()));
            setAccessibleDescription(goal);
            setToolTip(goal);
        }
        layout->addWidget(icon, 0, Qt::AlignTop);

        auto *labels = new QWidget(this);
        labels->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto *term = languageLabel(expression.content, labels);
        terms = new QBoxLayout(QBoxLayout::TopToBottom, labels);
        terms->setSizeConstraint(QLayout::SetNoConstraint);
        terms->setContentsMargins(0, 0, 0, 0);
        terms->setSpacing(Theme::metric("spaceTight"));
        terms->addWidget(term);
        layout->addWidget(labels, 1);

        if (!expression.englishVariant.isEmpty()) {
            english = languageLabel(expression.englishVariant, labels, "fontCaption", "textSecondary");
            english->setAlignment(Qt::AlignRight | Qt::AlignTop);
            terms->addWidget(english);
            inlineWidth = 3 * inset + iconSize + Theme::metric("spaceMd")
                + term->fontMetrics().horizontalAdvance(expression.content)
                + english->fontMetrics().horizontalAdvance(expression.englishVariant);
        }
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QFrame::resizeEvent(event);
        if (!english) {
            return;
        }
        const bool stacked = event->size().width() < inlineWidth;
        const auto direction = stacked ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
        if (direction == terms->direction()) {
            return;
        }
        terms->setDirection(direction);
        terms->setSpacing(Theme::metric(stacked ? "spaceTight" : "spaceMd"));
        terms->setStretch(0, stacked ? 0 : 1);
        english->setWordWrap(stacked);
        auto policy = english->sizePolicy();
        policy.setHorizontalPolicy(stacked ? QSizePolicy::Ignored : QSizePolicy::Preferred);
        policy.setHeightForWidth(stacked);
        english->setSizePolicy(policy);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            event->accept();
            const auto openEditor = edit;
            openEditor();
            return;
        }
        QFrame::mouseDoubleClickEvent(event);
    }

    void keyPressEvent(QKeyEvent *event) override {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            event->accept();
            const auto openEditor = edit;
            openEditor();
            return;
        }
        QFrame::keyPressEvent(event);
    }

private:
    std::function<void()> edit;
    QBoxLayout *terms;
    QLabel *english = nullptr;
    int inlineWidth = 0;
};

void setNavigationCount(QTreeWidgetItem &item, const qsizetype count) {
    auto font = item.treeWidget()->font();
    font.setPixelSize(Theme::metric("fontCaption"));
    item.setFont(1, font);
    item.setForeground(1, Theme::color("textSecondary"));
    item.setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    item.setText(1, QString::number(count));
}
}

LanguageView::LanguageView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    const int inset = Theme::metric("spaceMd");
    auto *viewLayout = new QVBoxLayout(this);
    viewLayout->setContentsMargins(0, 0, 0, 0);
    auto *splitter = new WorkspaceSplitter(Qt::Horizontal, this);
    viewLayout->addWidget(splitter);

    navigation = new QTreeWidget(splitter);
    navigation->setAccessibleName("Ausdrucksgruppen, Kontexte und Bedeutungen");
    navigation->setMinimumWidth(170);
    navigation->setColumnCount(2);
    navigation->setHeaderHidden(true);
    navigation->header()->setStretchLastSection(false);
    navigation->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    navigation->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    navigation->setFrameShape(QFrame::NoFrame);
    navigation->setSelectionBehavior(QAbstractItemView::SelectRows);
    navigation->setSelectionMode(QAbstractItemView::SingleSelection);
    navigation->setRootIsDecorated(false);
    navigation->setItemsExpandable(false);
    navigation->setExpandsOnDoubleClick(false);
    navigation->setIndentation(inset + Theme::metric("spaceXs"));
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    navigation->setMouseTracking(true);
    navigation->setStyleSheet(Theme::style(R"(
        QTreeWidget { background: ${surfaceBase}; }
        QTreeWidget::branch { border: none; }
        QTreeWidget::item { padding: ${spaceXs}px ${spaceSm}px; }
        QTreeWidget::item:hover { background: ${stateHover}; }
        QTreeWidget::item:selected { background: ${stateSelected}; color: ${textPrimary}; }
    )"));
    navigation->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(navigation, &QTreeWidget::customContextMenuRequested, this, &LanguageView::showNavigationMenu);
    splitter->addWidget(navigation);

    auto *main = new QWidget(splitter);
    splitter->addWidget(main);
    auto *layout = new QVBoxLayout(main);
    layout->setContentsMargins(inset, Theme::metric("spaceSm"), inset, 0);
    layout->setSpacing(Theme::metric("spaceSm"));

    auto *toolbar = new QHBoxLayout;
    search = addSearchField(*toolbar, "Ausdrücke suchen");
    search->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    search->setMinimumWidth(100);
    usageGoalFilter = addFilterComboBox(*toolbar, "Ziel");
    updateFilter(*usageGoalFilter, "Alle Ziele", {});
    layout->addLayout(toolbar);

    auto *replacementPanel = new QWidget(main);
    auto *replacementLayout = new QVBoxLayout(replacementPanel);
    replacementLayout->setContentsMargins(0, 0, 0, Theme::metric("spaceXs"));
    replacementLayout->setSpacing(Theme::metric("spaceTight"));
    auto *replacementTitle = languageLabel("Ausdrücke ersetzen", replacementPanel);
    auto titleFont = replacementTitle->font();
    titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    replacementTitle->setFont(titleFont);
    replacementLayout->addWidget(replacementTitle);
    replacementMessage = languageLabel("Ersetzungen werden geladen …", replacementPanel, "fontCaption", "textSecondary");
    replacementLayout->addWidget(replacementMessage);
    replacementScroll = new QScrollArea(replacementPanel);
    replacementScroll->setAccessibleName("Ausdrücke ersetzen");
    replacementScroll->setWidgetResizable(true);
    replacementScroll->setFrameShape(QFrame::NoFrame);
    replacementScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    replacementScroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    replacementScroll->hide();
    replacementLayout->addWidget(replacementScroll);
    layout->addWidget(replacementPanel);

    auto *divider = new QFrame(main);
    divider->setFixedHeight(Theme::metric("borderWidth"));
    divider->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    layout->addWidget(divider);

    listMessage = languageLabel("Ausdrücke werden geladen …", main, "fontCaption", "textSecondary");
    layout->addWidget(listMessage);

    expressionScroll = new QScrollArea(main);
    expressionScroll->setAccessibleName("Ausdrücke");
    expressionScroll->setWidgetResizable(true);
    expressionScroll->setFrameShape(QFrame::NoFrame);
    expressionScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    expressionScroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    expressionScroll->viewport()->installEventFilter(this);
    layout->addWidget(expressionScroll, 1);

    splitter->setSizes({235, 765});
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);

    connect(search, &QLineEdit::textChanged, this, &LanguageView::renderExpressions);
    connect(usageGoalFilter, &QComboBox::currentIndexChanged, this, &LanguageView::renderExpressions);
    connect(navigation, &QTreeWidget::currentItemChanged, this, &LanguageView::renderExpressions);
    connect(&apiClient, &ApiClient::expressionsChanged, this, &LanguageView::refresh);
    connect(&apiClient, &ApiClient::expressionReplacementsChanged, this, &LanguageView::refreshReplacements);
    refresh();
    refreshReplacements();
}

bool LanguageView::eventFilter(QObject *watched, QEvent *event) {
    if (watched == expressionScroll->viewport() && event->type() == QEvent::Resize) {
        arrangeExpressionGroups(static_cast<QResizeEvent *>(event)->size().width());
    }
    return QWidget::eventFilter(watched, event);
}

void LanguageView::createExpression() {
    if (loaded) {
        editExpression({});
        return;
    }
    createAfterLoad = true;
    if (!loading) {
        refresh();
    }
}

void LanguageView::createReplacement() {
    QDialog dialog(this);
    dialog.setWindowTitle("Ersetzung erstellen");
    auto *form = new QFormLayout(&dialog);
    auto *source = new QLineEdit(&dialog);
    auto *replacement = new QLineEdit(&dialog);
    form->addRow("Zu ersetzender Ausdruck", source);
    form->addRow("Ersatzausdruck", replacement);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Erstellen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto updateSave = [source, replacement, save] {
        save->setEnabled(!source->text().trimmed().isEmpty() && !replacement->text().trimmed().isEmpty());
    };
    connect(source, &QLineEdit::textChanged, &dialog, updateSave);
    connect(replacement, &QLineEdit::textChanged, &dialog, updateSave);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        dialog.setEnabled(false);
        apiClient.createExpressionReplacement(source->text().trimmed(), replacement->text().trimmed(),
                                              [editor = QPointer(&dialog)](const bool success) {
            if (editor) {
                editor->setEnabled(true);
                if (success) {
                    editor->accept();
                }
            }
        });
    });
    prepareFormDialog(dialog, *buttons);
    updateSave();
    source->setFocus();
    execDialog(dialog);
}

void LanguageView::createContext() {
    editContext(0, {});
}

void LanguageView::refresh() {
    loading = true;
    if (!loaded) {
        listMessage->setText("Ausdrücke werden geladen …");
    }
    apiClient.getLanguageData(*this, [this, request = ++requestId](std::optional<LanguageData> result) {
        if (request != requestId) {
            return;
        }
        loading = false;
        const bool openEditor = std::exchange(createAfterLoad, false);
        if (!result) {
            listMessage->setText("Ausdrücke konnten nicht geladen werden.");
            listMessage->show();
            return;
        }
        loaded = true;
        data = std::move(*result);
        updateFilter(*usageGoalFilter, "Alle Ziele", data.usageGoals);
        renderNavigation();
        const int scrollPosition = expressionScroll->verticalScrollBar()->value();
        renderExpressions();
        expressionScroll->verticalScrollBar()->setValue(scrollPosition);
        if (openEditor) {
            createExpression();
        }
    });
}

void LanguageView::refreshReplacements() {
    apiClient.getExpressionReplacements(*this, [this, request = ++replacementRequestId](auto replacements) {
        if (request != replacementRequestId) {
            return;
        }
        if (!replacements) {
            replacementMessage->setText("Ersetzungen konnten nicht geladen werden.");
            replacementMessage->show();
            return;
        }
        renderReplacements(*replacements);
    });
}

void LanguageView::renderReplacements(const std::vector<ExpressionReplacement> &replacements) {
    replacementMessage->setText("Noch keine Ersetzungen.");
    replacementMessage->setVisible(replacements.empty());
    replacementScroll->setVisible(!replacements.empty());
    if (replacements.empty()) {
        delete replacementScroll->takeWidget();
        return;
    }

    const int rowHeight = Theme::metric("fontTitle") + 2 * Theme::metric("spaceXs");
    auto *content = new QWidget;
    auto *rows = new QVBoxLayout(content);
    rows->setContentsMargins(0, 0, Theme::metric("spaceXs"), 0);
    rows->setSpacing(0);
    for (const auto &replacement : replacements) {
        auto *row = new QWidget(content);
        row->setFixedHeight(rowHeight);
        auto *layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(Theme::metric("spaceSm"));

        auto *check = new QCheckBox(row);
        check->setChecked(pendingReplacements.value(replacement.id, replacement.isDone));
        check->setEnabled(!pendingReplacements.contains(replacement.id));
        check->setAccessibleName(QString("%1 ersetzen durch %2").arg(replacement.sourceExpression,
                                                                      replacement.replacementExpression));
        check->setToolTip(replacement.isDone ? "Wieder öffnen" : "Als erledigt markieren");
        layout->addWidget(check);

        auto *source = new ElidedLabel(replacement.sourceExpression, row);
        auto *target = new ElidedLabel(replacement.replacementExpression, row);
        source->setToolTip(QString("<qt>%1</qt>").arg(replacement.sourceExpression.toHtmlEscaped()));
        target->setToolTip(QString("<qt>%1</qt>").arg(replacement.replacementExpression.toHtmlEscaped()));
        if (replacement.isDone) {
            const auto muted = Theme::style("color: ${textSecondary};");
            source->setStyleSheet(muted);
            target->setStyleSheet(muted);
        }
        auto *arrow = new QLabel(row);
        const int iconSize = Theme::metric("fontCaption");
        arrow->setPixmap(Icons::get(Icons::ArrowRight, Theme::color("textSecondary"))
                             .pixmap(QSize(iconSize, iconSize), row->devicePixelRatioF()));
        layout->addWidget(source, 1);
        layout->addWidget(arrow);
        layout->addWidget(target, 1);
        rows->addWidget(row);

        connect(check, &QCheckBox::toggled, this, [this, check, id = replacement.id](const bool isDone) {
            pendingReplacements.insert(id, isDone);
            check->setEnabled(false);
            apiClient.updateExpressionReplacementStatus(id, isDone,
                [view = QPointer(this), checkbox = QPointer(check), id, isDone](const bool success) {
                    if (!view) {
                        return;
                    }
                    view->pendingReplacements.remove(id);
                    if (checkbox) {
                        if (!success) {
                            const QSignalBlocker block(checkbox.data());
                            checkbox->setChecked(!isDone);
                        }
                        checkbox->setEnabled(true);
                    } else if (!success) {
                        view->refreshReplacements();
                    }
                });
        });
    }

    const int scrollPosition = replacementScroll->verticalScrollBar()->value();
    const int visibleRows = static_cast<int>(std::min<std::size_t>(replacements.size(), 3));
    replacementScroll->setFixedHeight(visibleRows * rowHeight);
    replacementScroll->setWidget(content);
    replacementScroll->verticalScrollBar()->setValue(scrollPosition);
}

void LanguageView::renderNavigation() {
    const QSignalBlocker block(navigation);
    const auto *selected = navigation->currentItem();
    const int selectedType = selected ? selected->type() : AllExpressionsItem;
    const int selectedGroupId = selected ? selected->data(0, IdRole).toInt() : 0;
    const int scrollPosition = navigation->verticalScrollBar()->value();
    navigation->clear();

    auto mainFont = navigation->font();
    mainFont.setPixelSize(Theme::metric("fontTitle"));
    mainFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    auto meaningFont = navigation->font();
    meaningFont.setPixelSize(Theme::metric("fontBody"));

    QHash<int, qsizetype> meaningCounts;
    for (const auto &expression : data.expressions) {
        ++meaningCounts[expression.meaningId];
    }
    auto *all = new QTreeWidgetItem(navigation, {"Alle Ausdrücke"}, AllExpressionsItem);
    all->setFont(0, mainFont);
    setNavigationCount(*all, static_cast<qsizetype>(data.expressions.size()));
    auto *unassigned = new QTreeWidgetItem(navigation, {"Nicht zugeordnet"}, UnassignedItem);
    unassigned->setFont(0, mainFont);
    setNavigationCount(*unassigned, meaningCounts.value(0));
    QTreeWidgetItem *restore = selectedType == UnassignedItem ? unassigned : all;

    auto *heading = new QTreeWidgetItem(navigation, {"Kontexte"}, ContextsHeadingItem);
    auto headingFont = navigation->font();
    headingFont.setPixelSize(Theme::metric("fontCaption"));
    heading->setFont(0, headingFont);
    heading->setForeground(0, Theme::color("textSecondary"));
    heading->setFlags(Qt::NoItemFlags);
    auto *addContext = new QToolButton(navigation);
    addContext->setAutoRaise(true);
    addContext->setIcon(Icons::get(Icons::Add));
    addContext->setToolTip("Kontext erstellen");
    addContext->setAccessibleName("Kontext erstellen");
    connect(addContext, &QToolButton::clicked, this, &LanguageView::createContext);
    navigation->setItemWidget(heading, 1, addContext);

    QHash<int, QTreeWidgetItem *> contexts;
    for (const auto &context : data.contexts) {
        auto *item = new QTreeWidgetItem(navigation, {context.name}, ContextItem);
        item->setData(0, IdRole, context.id);
        item->setFont(0, mainFont);
        item->setToolTip(0, QString("<qt>%1</qt>").arg(context.name.toHtmlEscaped()));
        contexts.insert(context.id, item);
        if (selectedType == ContextItem && selectedGroupId == context.id) {
            restore = item;
        }
    }

    QHash<int, qsizetype> contextCounts;
    for (const auto &meaning : data.meanings) {
        auto *item = new QTreeWidgetItem(contexts.value(meaning.contextId), {meaning.title}, MeaningItem);
        item->setData(0, IdRole, meaning.id);
        item->setFont(0, meaningFont);
        item->setForeground(0, Theme::color("textSecondary"));
        item->setToolTip(0, QString("<qt>%1</qt>").arg(meaning.title.toHtmlEscaped()));
        const auto count = meaningCounts.value(meaning.id);
        setNavigationCount(*item, count);
        contextCounts[meaning.contextId] += count;
        if (selectedType == MeaningItem && selectedGroupId == meaning.id) {
            restore = item;
        }
    }

    for (auto it = contexts.cbegin(); it != contexts.cend(); ++it) {
        setNavigationCount(*it.value(), contextCounts.value(it.key()));
        it.value()->setExpanded(true);
    }
    navigation->setCurrentItem(restore);
    navigation->verticalScrollBar()->setValue(scrollPosition);
}

void LanguageView::renderExpressions() {
    if (!loaded) {
        return;
    }
    const auto *selected = navigation->currentItem();
    const int groupType = selected ? selected->type() : AllExpressionsItem;
    const int groupId = selected ? selected->data(0, IdRole).toInt() : 0;
    const auto query = search->text().trimmed();
    const int goal = usageGoalFilter->currentData().toInt();

    QHash<int, int> meaningContexts;
    for (const auto &meaning : data.meanings) {
        meaningContexts.insert(meaning.id, meaning.contextId);
    }
    bool hasExpressions = false;
    QHash<int, QList<const Expression *>> matches;
    for (const auto &expression : data.expressions) {
        if ((groupType == UnassignedItem && expression.meaningId != 0) ||
            (groupType == ContextItem && meaningContexts.value(expression.meaningId) != groupId) ||
            (groupType == MeaningItem && expression.meaningId != groupId)) {
            continue;
        }
        hasExpressions = true;
        const bool matchesSearch = query.isEmpty() || expression.content.contains(query, Qt::CaseInsensitive) ||
            expression.englishVariant.contains(query, Qt::CaseInsensitive);
        if (matchesSearch && (goal == 0 || expression.usageGoalId == goal)) {
            matches[expression.meaningId].append(&expression);
        }
    }

    contextGrids.clear();
    auto *content = new QWidget;
    auto *sections = new QVBoxLayout(content);
    sections->setContentsMargins(0, 0, 0, Theme::metric("spaceSm"));
    sections->setSpacing(Theme::metric("spaceMd"));
    sections->setAlignment(Qt::AlignTop);
    const auto addContext = [this, sections, content](const QString &title) {
        auto *section = new QWidget(content);
        auto *layout = new QVBoxLayout(section);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(Theme::metric("spaceXs"));
        auto *label = languageLabel(title, section, "fontTitle");
        auto font = label->font();
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        label->setFont(font);
        layout->addWidget(label);
        auto *grid = new QGridLayout;
        grid->setHorizontalSpacing(Theme::metric("spaceLg"));
        grid->setVerticalSpacing(Theme::metric("spaceSm"));
        layout->addLayout(grid);
        sections->addWidget(section);
        contextGrids.push_back(grid);
        return grid;
    };

    for (const auto &context : data.contexts) {
        QGridLayout *grid = nullptr;
        for (const auto &meaning : data.meanings) {
            if (meaning.contextId != context.id) {
                continue;
            }
            const auto expressions = matches.constFind(meaning.id);
            if (expressions == matches.cend()) {
                continue;
            }
            if (!grid) {
                grid = addContext(context.name);
            }
            addExpressionGroup(*grid, meaning.title, expressions.value());
        }
    }
    const auto unassigned = matches.constFind(0);
    if (unassigned != matches.cend()) {
        auto *grid = addContext("Nicht zugeordnet");
        addExpressionGroup(*grid, {}, unassigned.value());
    }

    listMessage->setText(hasExpressions ? "Keine passenden Ausdrücke gefunden." : "Noch keine Ausdrücke vorhanden.");
    listMessage->setVisible(matches.isEmpty());
    expressionColumns = 0;
    arrangeExpressionGroups(expressionScroll->viewport()->width());
    expressionScroll->setWidget(content);
}

void LanguageView::addExpressionGroup(
    QGridLayout &grid, const QString &title, const QList<const Expression *> &entries
) {
    auto *group = new QWidget;
    auto *layout = new QVBoxLayout(group);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    if (!title.isEmpty()) {
        auto *heading = languageLabel(title, group, "fontCaption", "textSecondary");
        heading->setContentsMargins(Theme::metric("spaceXs"), 0, 0, Theme::metric("spaceTight"));
        auto font = heading->font();
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        heading->setFont(font);
        layout->addWidget(heading);
    }

    for (const auto *expression : entries) {
        const int id = expression->id;
        auto *row = new ExpressionRow(*expression, optionName(data.usageGoals, expression->usageGoalId),
                                      [this, id] { editExpressionById(id); }, group);
        row->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(row, &QWidget::customContextMenuRequested, this,
                [this, row, id, meaningId = expression->meaningId](const QPoint &position) {
                    showExpressionMenu(id, meaningId, row->mapToGlobal(position));
                });
        layout->addWidget(row);
    }
    grid.addWidget(group, grid.count(), 0, Qt::AlignTop);
}

void LanguageView::arrangeExpressionGroups(const int width) {
    const int gap = Theme::metric("spaceLg");
    const int columns = std::max(1, (width + gap) / (PreferredGroupWidth + gap));
    if (columns == expressionColumns) {
        return;
    }
    expressionColumns = columns;
    for (auto *grid : contextGrids) {
        Q_ASSERT(grid->count() > 0);
        QList<QWidget *> groups;
        while (auto *item = grid->takeAt(0)) {
            groups.append(item->widget());
            delete item;
        }
        const int usedColumns = std::min(columns, static_cast<int>(groups.size()));
        for (int column = 0; column < std::max(usedColumns, grid->columnCount()); ++column) {
            grid->setColumnStretch(column, column < usedColumns ? 1 : 0);
        }
        for (int index = 0; index < groups.size(); ++index) {
            grid->addWidget(groups.at(index), index / usedColumns, index % usedColumns, Qt::AlignTop);
        }
    }
}

void LanguageView::showNavigationMenu(const QPoint &position) {
    const auto *item = navigation->itemAt(position);
    const auto globalPosition = navigation->viewport()->mapToGlobal(position);
    if (item) {
        const int id = item->data(0, IdRole).toInt();
        if (item->type() == ContextItem) {
            const auto context = std::ranges::find(data.contexts, id, &LanguageContext::id);
            showContextMenu(*context, globalPosition);
            return;
        }
        if (item->type() == MeaningItem) {
            const auto meaning = std::ranges::find(data.meanings, id, &Meaning::id);
            showMeaningMenu(*meaning, globalPosition);
            return;
        }
    }
    QMenu menu(this);
    menu.addAction(Icons::get(Icons::Add), "Ausdruck erstellen", this, &LanguageView::createExpression);
    menu.addAction(Icons::get(Icons::Add), "Kontext erstellen", this, &LanguageView::createContext);
    menu.exec(globalPosition);
}

void LanguageView::showContextMenu(LanguageContext context, const QPoint &position) {
    QMenu menu(this);
    const auto *create = menu.addAction(Icons::get(Icons::Add), "Bedeutung erstellen");
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Kontext bearbeiten");
    auto *remove = menu.addAction(Icons::get(Icons::Delete), "Kontext löschen");
    if (std::ranges::any_of(data.meanings, [&context](const Meaning &meaning) {
            return meaning.contextId == context.id;
        })) {
        menu.setToolTipsVisible(true);
        remove->setToolTip("Zuerst die Bedeutungen verschieben oder löschen.");
        remove->setEnabled(false);
    }
    const auto *action = menu.exec(position);
    if (action == create) {
        editMeaning({0, context.id, {}});
    } else if (action == edit) {
        editContext(context.id, context.name);
    } else if (action == remove && QMessageBox::question(
                   this, "Kontext löschen", "Diesen Kontext löschen?",
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteLanguageContext(context.id);
    }
}

void LanguageView::showExpressionMenu(const int id, const int meaningId, const QPoint &position) {
    const auto expression = std::ranges::find(data.expressions, id, &Expression::id);
    if (expression == data.expressions.end()) {
        return;
    }
    QMenu menu(this);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Ausdruck bearbeiten");
    const auto *assign = menu.addAction("Zuordnung ändern");
    menu.addAction(Icons::get(Icons::Copy), "Ausdruck kopieren", &menu, [text = expression->content] {
        QApplication::clipboard()->setText(text);
    });
    if (!expression->englishVariant.isEmpty()) {
        menu.addAction(Icons::get(Icons::Copy), "Englische Variante kopieren", &menu, [text = expression->englishVariant] {
            QApplication::clipboard()->setText(text);
        });
    }
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Ausdruck löschen");
    const auto *action = menu.exec(position);
    if (action == edit) {
        editExpressionById(id);
    } else if (action == assign) {
        changeAssignment(id, meaningId);
    } else if (action == remove && QMessageBox::question(
                   this, "Ausdruck löschen", "Diesen Ausdruck löschen?",
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteExpression(id);
    }
}

void LanguageView::showMeaningMenu(Meaning meaning, const QPoint &position) {
    QMenu menu(this);
    const auto *create = menu.addAction(Icons::get(Icons::Add), "Ausdruck erstellen");
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Bedeutung bearbeiten");
    const auto *remove = menu.addAction(Icons::get(Icons::Delete), "Bedeutung löschen");
    const auto *action = menu.exec(position);
    if (action == create) {
        Expression expression{};
        expression.meaningId = meaning.id;
        editExpression(std::move(expression));
    } else if (action == edit) {
        editMeaning(std::move(meaning));
    } else if (action == remove && QMessageBox::question(
                   this, "Bedeutung löschen", "Diese Bedeutung löschen? Ihre Ausdrücke bleiben ohne Zuordnung erhalten.",
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        apiClient.deleteMeaning(meaning.id);
    }
}

void LanguageView::editContext(const int id, const QString &name) {
    const auto result = showTextInputDialog(this, id == 0 ? "Kontext erstellen" : "Kontext bearbeiten",
                                            "Name", id == 0 ? "Erstellen" : "Speichern", name);
    if (result && !result->trimmed().isEmpty()) {
        apiClient.saveLanguageContext(id, result->trimmed());
    }
}

void LanguageView::editMeaning(Meaning meaning) {
    QDialog dialog(this);
    dialog.setWindowTitle(meaning.id == 0 ? "Bedeutung erstellen" : "Bedeutung bearbeiten");
    auto *form = new QFormLayout(&dialog);
    auto *context = new QComboBox(&dialog);
    addContexts(*context, data);
    context->setCurrentIndex(context->findData(meaning.contextId));
    form->addRow("Kontext", context);
    auto *title = new QLineEdit(meaning.title, &dialog);
    form->addRow("Titel", title);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText(meaning.id == 0 ? "Erstellen" : "Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    const auto updateSave = [&] {
        save->setEnabled(context->currentIndex() >= 0 && !title->text().trimmed().isEmpty());
    };
    connect(context, &QComboBox::currentIndexChanged, &dialog, updateSave);
    connect(title, &QLineEdit::textChanged, &dialog, updateSave);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    updateSave();
    title->setFocus();
    if (execDialog(dialog) == QDialog::Accepted) {
        apiClient.saveMeaning(meaning.id, context->currentData().toInt(), title->text().trimmed());
    }
}

void LanguageView::changeAssignment(const int id, const int meaningId) {
    QDialog dialog(this);
    dialog.setWindowTitle("Zuordnung ändern");
    auto *form = new QFormLayout(&dialog);
    auto *meaning = new QComboBox(&dialog);
    meaning->addItem("Nicht zugeordnet", 0);
    addMeanings(*meaning, data);
    meaning->setCurrentIndex(std::max(0, meaning->findData(meaningId)));
    form->addRow("Bedeutung", meaning);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    if (execDialog(dialog) == QDialog::Accepted && meaning->currentData().toInt() != meaningId) {
        apiClient.updateExpressionMeaning(id, meaning->currentData().toInt());
    }
}

void LanguageView::editExpressionById(const int id) {
    const auto expression = std::ranges::find(data.expressions, id, &Expression::id);
    if (expression != data.expressions.end()) {
        editExpression(*expression);
    }
}

void LanguageView::editExpression(Expression expression) {
    QDialog dialog(this);
    dialog.setWindowTitle(expression.id == 0 ? "Ausdruck erstellen" : "Ausdruck bearbeiten");
    auto *form = new QFormLayout(&dialog);

    auto *content = new QLineEdit(expression.content, &dialog);
    form->addRow("Ausdruck", content);
    auto *englishVariant = new QLineEdit(expression.englishVariant, &dialog);
    form->addRow("Englische Variante (optional)", englishVariant);

    auto *goal = new QComboBox(&dialog);
    addOptions(*goal, data.usageGoals);
    goal->setCurrentIndex(goal->findData(expression.usageGoalId));
    form->addRow("Ziel", goal);

    auto *meaning = new QComboBox(&dialog);
    meaning->addItem("Ohne Bedeutung", 0);
    if (!data.contexts.empty()) {
        meaning->addItem("Neue Bedeutung erstellen", NewMeaning);
    }
    addMeanings(*meaning, data);
    meaning->setCurrentIndex(std::max(0, meaning->findData(expression.meaningId)));
    form->addRow("Bedeutung", meaning);
    auto *newTitle = new QLineEdit(&dialog);
    form->addRow("Titel der Bedeutung", newTitle);
    auto *newContext = new QComboBox(&dialog);
    newContext->addItem("Kontext auswählen", 0);
    addContexts(*newContext, data);
    form->addRow("Kontext der Bedeutung", newContext);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");

    const auto updateForm = [&] {
        const bool createMeaning = meaning->currentData().toInt() == NewMeaning;
        const bool resize = form->isRowVisible(newTitle) != createMeaning;
        form->setRowVisible(newTitle, createMeaning);
        form->setRowVisible(newContext, createMeaning);
        if (resize && dialog.isVisible()) {
            dialog.adjustSize();
        }

        save->setEnabled(!content->text().trimmed().isEmpty() &&
                         (!createMeaning || (!newTitle->text().trimmed().isEmpty() && newContext->currentIndex() > 0)));
    };
    connect(meaning, &QComboBox::currentIndexChanged, &dialog, updateForm);
    connect(newContext, &QComboBox::currentIndexChanged, &dialog, updateForm);
    connect(newTitle, &QLineEdit::textChanged, &dialog, updateForm);
    connect(content, &QLineEdit::textChanged, &dialog, updateForm);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const int meaningId = meaning->currentData().toInt();
        expression.meaningId = meaningId == NewMeaning ? 0 : meaningId;
        expression.content = content->text().trimmed();
        expression.englishVariant = englishVariant->text().trimmed();
        expression.usageGoalId = goal->currentData().toInt();

        dialog.setEnabled(false);
        apiClient.saveExpression(expression, meaningId == NewMeaning ? newTitle->text().trimmed() : QString{},
                                 meaningId == NewMeaning ? newContext->currentData().toInt() : 0,
                                 [editor = QPointer(&dialog)](const bool success) {
            if (editor) {
                editor->setEnabled(true);
                if (success) {
                    editor->accept();
                }
            }
        });
    });
    updateForm();
    prepareFormDialog(dialog, *buttons);
    dialog.adjustSize();
    content->setFocus();
    execDialog(dialog);
}
