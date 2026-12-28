#include "LanguageView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHash>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

namespace {
constexpr int NewMeaning = -1;
constexpr int UseMoreOften = 2;
constexpr int UseLessOften = 3;
constexpr int AvoidUsage = 4;
constexpr int MeaningCardWidth = 320;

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
        auto *terms = new QVBoxLayout(labels);
        terms->setContentsMargins(0, 0, 0, 0);
        terms->setSpacing(0);
        terms->addWidget(languageLabel(expression.content, labels));
        if (!expression.englishVariant.isEmpty()) {
            terms->addWidget(languageLabel(expression.englishVariant, labels, "fontCaption", "textSecondary"));
        }
        layout->addWidget(labels, 1);
    }

protected:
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
};

class MeaningCardStrip final : public QScrollArea {
public:
    MeaningCardStrip(QWidget *cards, QWidget *parent) : QScrollArea(parent) {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setFrameShape(QFrame::NoFrame);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setStyleSheet(Theme::style(Theme::transparentScrollArea));
        setWidget(cards);

        auto *bar = horizontalScrollBar();
        const auto fitHeight = [this, bar, height = cards->height()](const int min, const int max) {
            setFixedHeight(height + (max > min ? bar->sizeHint().height() : 0));
        };
        connect(bar, &QScrollBar::rangeChanged, this, fitHeight);
        fitHeight(bar->minimum(), bar->maximum());
    }

protected:
    void wheelEvent(QWheelEvent *event) override {
        const auto delta = event->pixelDelta().isNull() ? event->angleDelta() : event->pixelDelta();
        if (qAbs(delta.x()) > qAbs(delta.y())) {
            QScrollArea::wheelEvent(event);
        } else {
            event->ignore();
        }
    }
};

QFrame *makeLanguageHeading(const QString &title, const char *size, QWidget *parent) {
    auto *heading = new QFrame(parent);
    auto *layout = new QHBoxLayout(heading);
    const int inset = Theme::metric("spaceSm");
    layout->setContentsMargins(inset, Theme::metric("spaceTight"), inset, Theme::metric("spaceTight"));
    layout->setSpacing(Theme::metric("spaceXs"));
    auto *label = languageLabel(title, heading, size);
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto font = label->font();
    font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    label->setFont(font);
    layout->addWidget(label, 1);
    return heading;
}

void addHeadingMenu(QFrame &heading, const QString &label, std::function<void(const QPoint &)> openMenu) {
    auto *button = new QToolButton(&heading);
    button->setAutoRaise(true);
    button->setIcon(Icons::get(Icons::Options));
    button->setToolTip(label);
    button->setAccessibleName(label);
    heading.layout()->addWidget(button);
    QObject::connect(button, &QToolButton::clicked, &heading, [button, openMenu] {
        openMenu(button->mapToGlobal(QPoint(0, button->height())));
    });
    heading.setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(&heading, &QWidget::customContextMenuRequested, &heading, [&heading, openMenu](const QPoint &position) {
        openMenu(heading.mapToGlobal(position));
    });
}
}

LanguageView::LanguageView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    setStyleSheet(Theme::style(R"(
        QFrame#languageContextBar { background: ${surfaceRaised}; }
        QFrame#languageMeaningCard {
            background: ${surfaceBase};
            border: ${borderWidth}px solid ${borderSubtle};
            border-radius: 0;
        }
        QFrame#languageMeaningHeading { background: ${surfaceRaised}; }
    )"));

    const int inset = Theme::metric("spaceMd");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(inset, Theme::metric("spaceSm"), inset, 0);
    layout->setSpacing(Theme::metric("spaceSm"));

    auto *toolbar = new QHBoxLayout;
    search = addSearchField(*toolbar, "Kontexte, Bedeutungen und Ausdrücke suchen");
    search->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    search->setMinimumWidth(100);
    usageGoalFilter = addFilterComboBox(*toolbar, "Ziel");
    updateFilter(*usageGoalFilter, "Alle Ziele", {});

    auto *createButton = new QToolButton(this);
    createButton->setText("Erstellen");
    createButton->setIcon(Icons::get(Icons::Add));
    createButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    createButton->setFixedHeight(Theme::metric("formFieldHeight"));
    createButton->setAutoRaise(true);
    createButton->setPopupMode(QToolButton::InstantPopup);
    auto *createMenu = new QMenu(createButton);
    createMenu->addAction(Icons::get(Icons::Add), "Ausdruck erstellen", this, &LanguageView::createExpression);
    createMenu->addAction(Icons::get(Icons::Add), "Kontext erstellen", this, &LanguageView::createContext);
    createButton->setMenu(createMenu);
    toolbar->addWidget(createButton);
    layout->addLayout(toolbar);

    listMessage = languageLabel("Sprachbereich wird geladen …", this, "fontCaption", "textSecondary");
    layout->addWidget(listMessage);

    expressionScroll = new QScrollArea(this);
    expressionScroll->setAccessibleName("Kontexte, Bedeutungen und Ausdrücke");
    expressionScroll->setWidgetResizable(true);
    expressionScroll->setFrameShape(QFrame::NoFrame);
    expressionScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    expressionScroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    layout->addWidget(expressionScroll, 1);

    connect(search, &QLineEdit::textChanged, this, &LanguageView::renderExpressions);
    connect(usageGoalFilter, &QComboBox::currentIndexChanged, this, &LanguageView::renderExpressions);
    connect(&apiClient, &ApiClient::expressionsChanged, this, &LanguageView::refresh);
    refresh();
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

void LanguageView::createContext() {
    editContext(0, {});
}

void LanguageView::refresh() {
    loading = true;
    if (!loaded) {
        listMessage->setText("Sprachbereich wird geladen …");
    }
    apiClient.getLanguageData(*this, [this, request = ++requestId](std::optional<LanguageData> result) {
        if (request != requestId) {
            return;
        }
        loading = false;
        const bool openEditor = std::exchange(createAfterLoad, false);
        if (!result) {
            listMessage->setText("Sprachbereich konnte nicht geladen werden.");
            listMessage->show();
            return;
        }
        loaded = true;
        data = std::move(*result);
        updateFilter(*usageGoalFilter, "Alle Ziele", data.usageGoals);
        const int scrollPosition = expressionScroll->verticalScrollBar()->value();
        QHash<int, int> cardPositions;
        if (const auto *content = expressionScroll->widget()) {
            for (auto *strip : content->findChildren<QScrollArea *>()) {
                cardPositions.insert(strip->property("languageContextId").toInt(), strip->horizontalScrollBar()->value());
            }
        }
        renderExpressions();
        expressionScroll->verticalScrollBar()->setValue(scrollPosition);
        for (auto *strip : expressionScroll->widget()->findChildren<QScrollArea *>()) {
            strip->horizontalScrollBar()->setValue(cardPositions.value(strip->property("languageContextId").toInt()));
        }
        if (openEditor) {
            createExpression();
        }
    });
}

void LanguageView::renderExpressions() {
    if (!loaded) {
        return;
    }
    const auto query = search->text().trimmed();
    const int goal = usageGoalFilter->currentData().toInt();
    const auto matchesQuery = [&query](const QString &text) {
        return query.isEmpty() || text.contains(query, Qt::CaseInsensitive);
    };

    QHash<int, QList<const Expression *>> expressionsByMeaning;
    for (const auto &expression : data.expressions) {
        if (goal == 0 || expression.usageGoalId == goal) {
            expressionsByMeaning[expression.meaningId].append(&expression);
        }
    }
    QHash<int, QList<const Meaning *>> meaningsByContext;
    for (const auto &meaning : data.meanings) {
        meaningsByContext[meaning.contextId].append(&meaning);
    }

    const auto visibleExpressions = [&expressionsByMeaning, &matchesQuery](const int meaningId, const bool parentMatches) {
        const auto entries = expressionsByMeaning.value(meaningId);
        if (parentMatches) {
            return entries;
        }
        QList<const Expression *> matches;
        for (const auto *expression : entries) {
            if (matchesQuery(expression->content) || matchesQuery(expression->englishVariant)) {
                matches.append(expression);
            }
        }
        return matches;
    };

    auto *content = new QWidget(expressionScroll->viewport());
    auto *sections = new QVBoxLayout(content);
    sections->setContentsMargins(0, 0, 0, Theme::metric("spaceSm"));
    sections->setSpacing(Theme::metric("spaceMd"));
    sections->setAlignment(Qt::AlignTop);
    const auto addSection = [content, sections](const QString &title) {
        auto *section = new QWidget(content);
        auto *layout = new QVBoxLayout(section);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(Theme::metric("spaceXs"));
        auto *bar = makeLanguageHeading(title, "fontTitle", section);
        bar->setObjectName("languageContextBar");
        bar->setMinimumHeight(Theme::metric("compactFieldHeight"));
        layout->addWidget(bar);
        sections->addWidget(section);
        return std::pair{layout, bar};
    };

    const QString unassignedTitle = "Nicht zugeordnet";
    const auto unassigned = visibleExpressions(0, matchesQuery(unassignedTitle));
    if (!unassigned.isEmpty()) {
        addExpressionRows(*addSection(unassignedTitle).first, unassigned);
    }

    for (const auto &context : data.contexts) {
        const bool contextMatches = matchesQuery(context.name);
        QList<std::pair<const Meaning *, QList<const Expression *>>> visibleMeanings;
        const auto meanings = meaningsByContext.value(context.id);
        for (const auto *meaning : meanings) {
            const bool meaningMatches = contextMatches || matchesQuery(meaning->title);
            auto entries = visibleExpressions(meaning->id, meaningMatches);
            if (!entries.isEmpty() || (goal == 0 && meaningMatches)) {
                visibleMeanings.append(std::pair{meaning, std::move(entries)});
            }
        }
        if (visibleMeanings.isEmpty() && (goal != 0 || !contextMatches)) {
            continue;
        }

        auto [section, bar] = addSection(context.name);
        addHeadingMenu(*bar, "Kontext verwalten", [this, context](const QPoint &position) {
            showContextMenu(context, position);
        });
        if (visibleMeanings.isEmpty()) {
            continue;
        }

        auto *cards = new QWidget(section->parentWidget());
        auto *row = new QHBoxLayout(cards);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(Theme::metric("spaceSm"));
        for (const auto &[meaning, entries] : visibleMeanings) {
            auto *card = new QFrame(cards);
            card->setObjectName("languageMeaningCard");
            auto *layout = new QVBoxLayout(card);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(0);

            auto *heading = makeLanguageHeading(meaning->title, "fontBody", card);
            heading->setObjectName("languageMeaningHeading");
            addHeadingMenu(*heading, "Bedeutung verwalten", [this, meaning = *meaning](const QPoint &position) {
                showMeaningMenu(meaning, position);
            });
            layout->addWidget(heading);
            addExpressionRows(*layout, entries);

            card->ensurePolished();
            const int height = layout->hasHeightForWidth()
                ? layout->totalHeightForWidth(MeaningCardWidth) : layout->sizeHint().height();
            card->setFixedSize(MeaningCardWidth, height);
            row->addWidget(card, 0, Qt::AlignTop);
        }

        cards->setFixedSize(row->sizeHint());
        auto *strip = new MeaningCardStrip(cards, section->parentWidget());
        strip->setAccessibleName(QString("Bedeutungen in %1").arg(context.name));
        strip->setProperty("languageContextId", context.id);
        section->addWidget(strip);
    }

    const bool empty = sections->count() == 0;
    listMessage->setText(query.isEmpty() && goal == 0
        ? "Noch keine Kontexte oder Ausdrücke vorhanden." : "Keine Treffer.");
    listMessage->setVisible(empty);
    expressionScroll->setWidget(content);
}

void LanguageView::addExpressionRows(QVBoxLayout &layout, const QList<const Expression *> &entries) {
    for (const auto *expression : entries) {
        const int id = expression->id;
        auto *row = new ExpressionRow(*expression, optionName(data.usageGoals, expression->usageGoalId),
                                      [this, id] { editExpressionById(id); }, layout.parentWidget());
        row->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(row, &QWidget::customContextMenuRequested, this,
                [this, row, id, meaningId = expression->meaningId](const QPoint &position) {
                    showExpressionMenu(id, meaningId, row->mapToGlobal(position));
                });
        layout.addWidget(row);
    }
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
