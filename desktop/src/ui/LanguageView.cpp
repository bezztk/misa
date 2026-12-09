#include "LanguageView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "ListUi.h"
#include "Theme.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStringList>
#include <QTableWidget>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr int NewMeaning = -1;
constexpr int AnyLanguage = -1;

QLabel *plainLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setMinimumWidth(1);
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

void updateFilter(QComboBox &combo, const QString &all, const std::vector<LanguageOption> &options) {
    const QSignalBlocker block(&combo);
    const int selected = combo.currentData().toInt();
    combo.clear();
    combo.addItem(all, 0);
    addOptions(combo, options);
    combo.setCurrentIndex(std::max(0, combo.findData(selected)));
}

QString translationStatus(const ExpressionTranslation &translation) {
    return translation.noDirectTranslation ? "Keine direkte Übersetzung" : "Noch nicht erfasst";
}

void addDetailText(QVBoxLayout &layout, QWidget *parent, const QString &text, const bool secondary = false) {
    auto *label = plainLabel(text, parent);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (secondary) {
        label->setStyleSheet(Theme::style("color: ${textSecondary};"));
    }
    layout.addWidget(label);
}
}

LanguageView::LanguageView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    auto *layout = new QVBoxLayout(this);
    const int inset = Theme::metric("spaceLg");
    layout->setContentsMargins(inset, inset, inset, inset);
    layout->setSpacing(Theme::metric("spaceSm"));

    auto *toolbar = new QHBoxLayout;
    search = addSearchField(*toolbar, "In Deutsch, Englisch und Türkisch suchen");
    auto *create = new QPushButton(Icons::get(Icons::Add), "Ausdruck erstellen", this);
    connect(create, &QPushButton::clicked, this, &LanguageView::createExpression);
    toolbar->addWidget(create);
    layout->addLayout(toolbar);

    auto *filters = new QHBoxLayout;
    typeFilter = addFilterComboBox(*filters, "Ausdruckstyp");
    partOfSpeechFilter = addFilterComboBox(*filters, "Wortart");
    languageFilter = addFilterComboBox(*filters, "Sprache");
    usageGoalFilter = addFilterComboBox(*filters, "Sprachgebrauchsziel");
    favoriteFilter = addFilterComboBox(*filters, "Favoriten");
    updateFilter(*typeFilter, "Alle Typen", {});
    updateFilter(*partOfSpeechFilter, "Alle Wortarten", {});
    updateFilter(*usageGoalFilter, "Alle Gebrauchsziele", {});
    languageFilter->addItem("Alle Sprachen", AnyLanguage);
    QStringList headers;
    for (std::size_t index = 0; index < std::size(expressionLanguages); ++index) {
        const auto name = QString::fromUtf8(expressionLanguages[index].name);
        languageFilter->addItem(name, static_cast<int>(index));
        headers.append(name);
    }
    favoriteFilter->addItem("Alle Einträge", false);
    favoriteFilter->addItem("Nur Favoriten", true);
    filters->addStretch();
    layout->addLayout(filters);

    listMessage = plainLabel("Ausdrücke werden geladen …", this);
    listMessage->setStyleSheet(Theme::style("color: ${textSecondary};"));
    layout->addWidget(listMessage);

    auto *splitter = new WorkspaceSplitter(Qt::Vertical, this);
    layout->addWidget(splitter, 1);
    table = new QTableWidget(0, headers.size() + 1, splitter);
    headers.append("Typ / Wortart");
    table->setHorizontalHeaderLabels(headers);
    table->setAccessibleName("Ausdrücke");
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->setFrameShape(QFrame::NoFrame);
    table->setWordWrap(false);
    table->setStyleSheet(Theme::style(Theme::learningTable));
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(Theme::metric("formFieldHeight"));
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(headers.size() - 1, QHeaderView::ResizeToContents);
    splitter->addWidget(table);

    details = new QScrollArea(splitter);
    details->setWidgetResizable(true);
    details->setFrameShape(QFrame::NoFrame);
    details->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    details->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    details->hide();
    splitter->addWidget(details);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);

    connect(search, &QLineEdit::textChanged, this, &LanguageView::applyFilters);
    for (auto *filter : {typeFilter, partOfSpeechFilter, languageFilter, usageGoalFilter, favoriteFilter}) {
        connect(filter, &QComboBox::currentIndexChanged, this, &LanguageView::applyFilters);
    }
    connect(table, &QTableWidget::itemSelectionChanged, this, &LanguageView::renderDetails);
    connect(table, &QTableWidget::cellDoubleClicked, this, [this](const int row) {
        editExpression(data.expressions[row]);
    });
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
        updateFilter(*typeFilter, "Alle Typen", data.expressionTypes);
        updateFilter(*partOfSpeechFilter, "Alle Wortarten", data.partsOfSpeech);
        updateFilter(*usageGoalFilter, "Alle Gebrauchsziele", data.usageGoals);
        renderTable();
        if (openEditor) {
            createExpression();
        }
    });
}

void LanguageView::renderTable() {
    const int previousId = table->currentItem() ? table->currentItem()->data(Qt::UserRole).toInt() : 0;
    int previousRow = -1;
    {
        const QSignalBlocker block(table);
        table->clearContents();
        table->setRowCount(static_cast<int>(data.expressions.size()));
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto &expression = data.expressions[row];
            if (expression.id == previousId) {
                previousRow = row;
            }
            for (std::size_t column = 0; column < expression.translations.size(); ++column) {
                const auto &translation = expression.translations[column];
                const auto goal = optionName(data.usageGoals, translation.usageGoalId);
                QString prefix;
                if (translation.isFavorite) {
                    prefix += "★ ";
                }
                if (translation.usageGoalId != NeutralUsageGoalId) {
                    switch (translation.usageGoalId) {
                        case 2: prefix += "↑ "; break;
                        case 3: prefix += "↓ "; break;
                        case 4: prefix += "× "; break;
                    }
                }
                if (!translation.exampleSentence.isEmpty()) {
                    prefix += "▤ ";
                }
                const auto content = translation.content.isEmpty() ? translationStatus(translation) : translation.content;
                const auto display = translation.content.isEmpty() && !translation.noDirectTranslation ? QString("—") : content;
                auto *item = new QTableWidgetItem(prefix + display);
                item->setData(Qt::UserRole, expression.id);
                if (translation.isFavorite) {
                    auto font = item->font();
                    font.setBold(true);
                    item->setFont(font);
                }
                if (translation.usageGoalId != NeutralUsageGoalId) {
                    item->setForeground(Theme::color("accent"));
                } else if (translation.content.isEmpty()) {
                    item->setForeground(Theme::color("textSecondary"));
                }
                QStringList tooltip{content, "Sprachgebrauchsziel: " + goal};
                if (translation.isFavorite) {
                    tooltip.append("Favorit");
                }
                if (!translation.exampleSentence.isEmpty()) {
                    tooltip.append("Beispielsatz: " + translation.exampleSentence);
                }
                item->setToolTip(tooltip.join('\n').toHtmlEscaped().replace('\n', "<br>"));
                table->setItem(row, static_cast<int>(column), item);
            }
            QString type = optionName(data.expressionTypes, expression.expressionTypeId);
            if (expression.partOfSpeechId != 0) {
                type += " · " + optionName(data.partsOfSpeech, expression.partOfSpeechId);
            }
            auto *typeItem = new QTableWidgetItem(expression.explanation.isEmpty() ? type : "ⓘ " + type);
            typeItem->setData(Qt::UserRole, expression.id);
            if (!expression.explanation.isEmpty()) {
                typeItem->setToolTip("Erklärung vorhanden");
            }
            table->setItem(row, table->columnCount() - 1, typeItem);
        }
        table->setCurrentCell(previousRow, 0);
    }
    applyFilters();
}

void LanguageView::applyFilters() {
    if (!loaded) {
        return;
    }
    const auto query = search->text().trimmed();
    const int type = typeFilter->currentData().toInt();
    const int partOfSpeech = partOfSpeechFilter->currentData().toInt();
    const int language = languageFilter->currentData().toInt();
    const int goal = usageGoalFilter->currentData().toInt();
    const bool favorites = favoriteFilter->currentData().toBool();

    int firstVisible = -1;
    {
        const QSignalBlocker block(table);
        for (int row = 0; row < table->rowCount(); ++row) {
            const auto &expression = data.expressions[row];
            const bool matchesSearch = query.isEmpty() || std::ranges::any_of(expression.translations,
                [&query](const auto &translation) { return translation.content.contains(query, Qt::CaseInsensitive); });
            const auto matchesPreferences = [goal, favorites](const ExpressionTranslation &translation) {
                return (goal == 0 || translation.usageGoalId == goal) && (!favorites || translation.isFavorite);
            };
            const bool matchesLanguage = language == AnyLanguage
                ? std::ranges::any_of(expression.translations, matchesPreferences)
                : !expression.translations[language].content.isEmpty() && matchesPreferences(expression.translations[language]);
            const bool visible = matchesSearch && matchesLanguage &&
                (type == 0 || type == expression.expressionTypeId) &&
                (partOfSpeech == 0 || partOfSpeech == expression.partOfSpeechId);
            table->setRowHidden(row, !visible);
            if (visible && firstVisible < 0) {
                firstVisible = row;
            }
        }
        if (table->currentRow() < 0 || table->isRowHidden(table->currentRow())) {
            table->setCurrentCell(firstVisible, 0);
        }
    }
    listMessage->setText(data.expressions.empty() ? "Noch keine Ausdrücke vorhanden." : "Keine passenden Ausdrücke gefunden.");
    listMessage->setVisible(firstVisible < 0);
    renderDetails();
}

void LanguageView::renderDetails() {
    const int row = table->currentRow();
    if (row < 0 || table->isRowHidden(row)) {
        details->hide();
        return;
    }
    const auto &selected = data.expressions[row];
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceXs"));
    layout->addWidget(createDetails(selected, true, content));

    if (selected.meaningId != 0) {
        bool showHeading = true;
        for (const auto &expression : data.expressions) {
            if (expression.id != selected.id && expression.meaningId == selected.meaningId) {
                if (std::exchange(showHeading, false)) {
                    layout->addWidget(plainLabel("Weitere Ausdrücke dieser Bedeutung", content));
                }
                layout->addWidget(createDetails(expression, false, content));
            }
        }
    }

    layout->addStretch();
    details->setWidget(content);
    details->show();
}

QWidget *LanguageView::createDetails(const Expression &expression, const bool selected, QWidget *parent) {
    auto *section = new QFrame(parent);
    section->setObjectName("expressionDetails");
    section->setStyleSheet(Theme::style("QFrame#expressionDetails { background: ${surfaceRaised}; }"));
    auto *layout = new QVBoxLayout(section);
    layout->setSpacing(Theme::metric("spaceXs"));

    auto *heading = new QHBoxLayout;
    QString type = optionName(data.expressionTypes, expression.expressionTypeId);
    if (expression.partOfSpeechId != 0) {
        type += " · " + optionName(data.partsOfSpeech, expression.partOfSpeechId);
    }
    auto *title = plainLabel(type, section);
    title->setStyleSheet("font-weight: 600;");
    heading->addWidget(title, 1);

    if (selected) {
        auto *edit = new QToolButton(section);
        edit->setIcon(Icons::get(Icons::Edit));
        edit->setToolTip("Ausdruck bearbeiten");
        edit->setAccessibleName(edit->toolTip());
        edit->setAutoRaise(true);
        connect(edit, &QToolButton::clicked, this, [this, expression] { editExpression(expression); });
        heading->addWidget(edit);

        auto *remove = new QToolButton(section);
        remove->setIcon(Icons::get(Icons::Delete));
        remove->setToolTip("Ausdruck löschen");
        remove->setAccessibleName(remove->toolTip());
        remove->setAutoRaise(true);
        connect(remove, &QToolButton::clicked, this, [this, id = expression.id] {
            if (QMessageBox::question(this, "Ausdruck löschen", "Diesen Ausdruck löschen?",
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                apiClient.deleteExpression(id);
            }
        });
        heading->addWidget(remove);
    }
    layout->addLayout(heading);

    const auto meaning = std::ranges::find(data.meanings, expression.meaningId, &Meaning::id);
    if (selected && meaning != data.meanings.end()) {
        auto *meaningRow = new QHBoxLayout;
        auto *label = plainLabel("Bedeutung: " + meaning->title, section);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        meaningRow->addWidget(label, 1);
        auto *actions = new QToolButton(section);
        actions->setText("Bedeutung");
        actions->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(actions);
        menu->addAction(Icons::get(Icons::Edit), "Bedeutung bearbeiten", this, [this, meaning = *meaning] {
            const auto title = showTextInputDialog(this, "Bedeutung bearbeiten", "Titel", "Speichern", meaning.title);
            if (title) {
                apiClient.updateMeaning(meaning.id, *title);
            }
        });
        menu->addAction(Icons::get(Icons::Delete), "Bedeutung löschen", this, [this, id = meaning->id] {
            if (QMessageBox::question(this, "Bedeutung löschen",
                                      "Diese Bedeutung löschen und ihre Ausdrücke aus der Gruppe lösen?",
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                apiClient.deleteMeaning(id);
            }
        });
        actions->setMenu(menu);
        meaningRow->addWidget(actions);
        layout->addLayout(meaningRow);
    }
    if (!expression.explanation.isEmpty()) {
        addDetailText(*layout, section, "Erklärung: " + expression.explanation);
    }

    auto *columns = new QHBoxLayout;
    for (std::size_t index = 0; index < expression.translations.size(); ++index) {
        const auto &translation = expression.translations[index];
        auto *column = new QVBoxLayout;
        column->setSpacing(Theme::metric("spaceTight"));
        auto *name = plainLabel(QString::fromUtf8(expressionLanguages[index].name), section);
        name->setStyleSheet(Theme::style("color: ${textSecondary}; font-weight: 600;"));
        column->addWidget(name);
        addDetailText(*column, section, translation.content.isEmpty() ? translationStatus(translation) : translation.content,
                      translation.content.isEmpty());
        if (!translation.exampleSentence.isEmpty()) {
            addDetailText(*column, section, "Beispiel: " + translation.exampleSentence, true);
        }
        auto goal = optionName(data.usageGoals, translation.usageGoalId);
        if (translation.isFavorite) {
            goal += " · ★ Favorit";
        }
        addDetailText(*column, section, goal, translation.usageGoalId == NeutralUsageGoalId && !translation.isFavorite);
        column->addStretch();
        columns->addLayout(column, 1);
    }
    layout->addLayout(columns);
    return section;
}

void LanguageView::editExpression(Expression expression) {
    QDialog dialog(this);
    dialog.setWindowTitle(expression.id == 0 ? "Ausdruck erstellen" : "Ausdruck bearbeiten");
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *type = new QComboBox(&dialog);
    addOptions(*type, data.expressionTypes);
    type->setCurrentIndex(type->findData(expression.expressionTypeId));
    form->addRow("Ausdruckstyp", type);

    auto *partOfSpeech = new QComboBox(&dialog);
    partOfSpeech->addItem("Wortart auswählen", 0);
    addOptions(*partOfSpeech, data.partsOfSpeech);
    partOfSpeech->setCurrentIndex(partOfSpeech->findData(expression.partOfSpeechId));
    form->addRow("Wortart", partOfSpeech);

    auto *meaning = new QComboBox(&dialog);
    meaning->addItem("Ohne Bedeutung", 0);
    meaning->addItem("Neue Bedeutung erstellen", NewMeaning);
    for (const auto &entry : data.meanings) {
        meaning->addItem(entry.title, entry.id);
    }
    meaning->setCurrentIndex(std::max(0, meaning->findData(expression.meaningId)));
    form->addRow("Bedeutung", meaning);
    auto *newTitle = new QLineEdit(&dialog);
    form->addRow("Titel der Bedeutung", newTitle);

    auto *explanation = new QPlainTextEdit(expression.explanation, &dialog);
    explanation->setFixedHeight(explanation->fontMetrics().lineSpacing() * 3 + Theme::metric("spaceSm"));
    form->addRow("Erklärung auf Deutsch", explanation);

    struct TranslationFields {
        QLineEdit *content;
        QPlainTextEdit *example;
        QCheckBox *noDirectTranslation;
        QComboBox *usageGoal;
        QCheckBox *favorite;
    };
    std::array<TranslationFields, std::size(expressionLanguages)> translations;
    auto *tabs = new QTabWidget(&dialog);
    for (std::size_t index = 0; index < translations.size(); ++index) {
        const auto &initial = expression.translations[index];
        auto *page = new QWidget(tabs);
        auto *fields = new QFormLayout(page);
        auto &[content, example, missing, goal, favorite] = translations[index];
        content = new QLineEdit(initial.content, page);
        example = new QPlainTextEdit(initial.exampleSentence, page);
        example->setFixedHeight(example->fontMetrics().lineSpacing() * 3 + Theme::metric("spaceSm"));
        missing = new QCheckBox("Keine direkte Übersetzung", page);
        missing->setChecked(initial.noDirectTranslation);
        goal = new QComboBox(page);
        addOptions(*goal, data.usageGoals);
        goal->setCurrentIndex(goal->findData(initial.usageGoalId));
        favorite = new QCheckBox("Favorit", page);
        favorite->setChecked(initial.isFavorite);
        fields->addRow("Ausdruck", content);
        fields->addRow(missing);
        fields->addRow("Beispielsatz", example);
        fields->addRow("Sprachgebrauchsziel", goal);
        fields->addRow(favorite);
        tabs->addTab(page, QString::fromUtf8(expressionLanguages[index].name));
        if (expression.id != 0 && !initial.content.isEmpty() &&
            expression.translations[tabs->currentIndex()].content.isEmpty()) {
            tabs->setCurrentIndex(static_cast<int>(index));
        }
    }
    layout->addWidget(tabs);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    layout->addWidget(buttons);

    const auto updateForm = [&] {
        const bool word = type->currentData().toInt() == WordExpressionTypeId;
        const bool createMeaning = meaning->currentData().toInt() == NewMeaning;
        form->setRowVisible(partOfSpeech, word);
        form->setRowVisible(newTitle, createMeaning);

        bool hasContent = false;
        for (const auto &fields : translations) {
            const bool filled = !fields.content->text().trimmed().isEmpty();
            hasContent |= filled;
            fields.noDirectTranslation->setEnabled(!filled);
            if (filled) {
                fields.noDirectTranslation->setChecked(false);
            }
        }
        save->setEnabled(hasContent && (!word || partOfSpeech->currentData().toInt() != 0) &&
                         (!createMeaning || !newTitle->text().trimmed().isEmpty()));
    };
    for (auto *combo : {type, partOfSpeech, meaning}) {
        connect(combo, &QComboBox::currentIndexChanged, &dialog, updateForm);
    }
    connect(newTitle, &QLineEdit::textChanged, &dialog, updateForm);
    for (const auto &fields : translations) {
        connect(fields.content, &QLineEdit::textChanged, &dialog, updateForm);
    }
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const int meaningId = meaning->currentData().toInt();
        expression.meaningId = meaningId == NewMeaning ? 0 : meaningId;
        expression.expressionTypeId = type->currentData().toInt();
        expression.partOfSpeechId = expression.expressionTypeId == WordExpressionTypeId ? partOfSpeech->currentData().toInt() : 0;
        expression.explanation = explanation->toPlainText().trimmed();
        for (std::size_t index = 0; index < translations.size(); ++index) {
            const auto &fields = translations[index];
            expression.translations[index] = {
                .content = fields.content->text().trimmed(),
                .exampleSentence = fields.example->toPlainText().trimmed(),
                .noDirectTranslation = fields.noDirectTranslation->isChecked(),
                .usageGoalId = fields.usageGoal->currentData().toInt(),
                .isFavorite = fields.favorite->isChecked()
            };
        }

        dialog.setEnabled(false);
        apiClient.saveExpression(expression, meaningId == NewMeaning ? newTitle->text().trimmed() : QString{},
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
    updateForm();
    translations[tabs->currentIndex()].content->setFocus();
    execDialog(dialog);
}
