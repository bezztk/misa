#include "LanguageView.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace {
constexpr struct {
    const char *code;
    const char *name;
} languages[] = {{"de", "Deutsch"}, {"en", "Englisch"}, {"tr", "Türkisch"}};

QLabel *plainLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QPlainTextEdit *addDetailField(QHBoxLayout &layout, QWidget *parent, const QString &name) {
    auto *column = new QVBoxLayout;
    column->setSpacing(Theme::metric("spaceTight"));
    column->addWidget(plainLabel(name, parent));
    auto *field = new QPlainTextEdit(parent);
    field->setAccessibleName(name);
    field->setReadOnly(true);
    field->setFrameShape(QFrame::NoFrame);
    field->setFixedHeight(field->fontMetrics().lineSpacing() * 3 + Theme::metric("spaceXs") * 2);
    column->addWidget(field);
    layout.addLayout(column, 1);
    return field;
}
}

LanguageView::LanguageView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client), list(new QScrollArea(this)), details(new QFrame(this)) {
    auto *layout = new QVBoxLayout(this);
    const int inset = Theme::metric("spaceLg");
    layout->setContentsMargins(inset, inset, inset, inset);
    layout->setSpacing(Theme::metric("spaceSm"));
    auto *toolbar = new QHBoxLayout;
    search = addSearchField(*toolbar, "Bedeutungen suchen");
    layout->addLayout(toolbar);

    list->setWidgetResizable(true);
    list->setFrameShape(QFrame::NoFrame);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(list, 1);

    details->setObjectName("wordDetails");
    details->setStyleSheet(Theme::style(R"(
        QFrame#wordDetails { background: ${surfaceRaised}; }
        QLabel#wordDetailsTitle { font-size: ${fontSection}px; font-weight: 600; }
        QPlainTextEdit { background: ${surfaceBase}; color: ${textSecondary}; }
    )"));
    auto *detailsLayout = new QVBoxLayout(details);
    detailsLayout->setSpacing(Theme::metric("spaceXs"));
    detailsTitle = plainLabel({}, details);
    detailsTitle->setObjectName("wordDetailsTitle");
    detailsTitle->setWordWrap(true);
    detailsLayout->addWidget(detailsTitle);
    auto *fields = new QHBoxLayout;
    exampleSentence = addDetailField(*fields, details, "Beispielsatz");
    explanation = addDetailField(*fields, details, "Erklärung");
    detailsLayout->addLayout(fields);
    layout->addWidget(details);
    details->hide();

    auto *loading = plainLabel("Bedeutungen werden geladen …", list);
    loading->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    list->setWidget(loading);
    connect(search, &QLineEdit::textChanged, this, &LanguageView::filterMeanings);
    connect(&apiClient, &ApiClient::meaningsChanged, this, &LanguageView::refresh);
    refresh();
}

void LanguageView::createMeaning() {
    editMeaning(0, {});
}

void LanguageView::refresh() {
    apiClient.getMeanings(*this, [this, request = ++requestId](std::vector<Meaning> data) {
        if (request != requestId) {
            return;
        }
        meanings = std::move(data);
        renderMeanings();
    });
}

void LanguageView::renderMeanings() {
    const int scrollPosition = list->verticalScrollBar()->value();
    auto *content = new QWidget;
    meaningRows = new QVBoxLayout(content);
    meaningRows->setContentsMargins(0, 0, Theme::metric("spaceXs"), 0);
    meaningRows->setSpacing(Theme::metric("spaceSm"));

    const Word *selection = nullptr;
    for (const auto &meaning : meanings) {
        meaningRows->addWidget(createMeaningSection(meaning, content));
        for (const auto &word : meaning.words) {
            if (word.id == selectedWordId) {
                selection = &word;
            }
        }
    }
    if (selectedWordId != 0) {
        showWordDetails(selection);
    }

    listMessage = plainLabel(meanings.empty() ? "Noch keine Bedeutungen vorhanden." : "Keine Bedeutungen gefunden.",
                             content);
    listMessage->setStyleSheet(Theme::style("color: ${textSecondary};"));
    meaningRows->addWidget(listMessage);
    meaningRows->addStretch();
    list->setWidget(content);
    filterMeanings();
    QTimer::singleShot(0, content, [this, scrollPosition] { list->verticalScrollBar()->setValue(scrollPosition); });
}

void LanguageView::filterMeanings() {
    if (!meaningRows) {
        return;
    }
    const QString query = search->text().trimmed();
    bool found = false;
    for (int index = 0; index < static_cast<int>(meanings.size()); ++index) {
        const bool matches = meanings[index].title.contains(query, Qt::CaseInsensitive);
        meaningRows->itemAt(index)->widget()->setVisible(matches);
        found |= matches;
    }
    listMessage->setVisible(!found);
}

QWidget *LanguageView::createMeaningSection(const Meaning &meaning, QWidget *parent) {
    auto *section = new QWidget(parent);
    auto *layout = new QVBoxLayout(section);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceTight"));
    auto *heading = plainLabel(meaning.title, section);
    heading->setWordWrap(true);
    heading->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    heading->setStyleSheet(Theme::style(R"(
        background: ${surfaceRaised}; color: ${textPrimary}; font-weight: 600;
        padding: ${spaceXs}px ${spaceSm}px;
    )"));
    layout->addWidget(heading);
    heading->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(heading, &QWidget::customContextMenuRequested, this,
            [this, heading, id = meaning.id, title = meaning.title](const QPoint &position) {
        auto *menu = new QMenu(heading);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addAction(Icons::get(Icons::Add), "Wort hinzufügen", this, [this, id] { editWord(id, {}); });
        menu->addAction(Icons::get(Icons::Edit), "Bedeutung bearbeiten", this,
                        [this, id, title] { editMeaning(id, title); });
        menu->addAction(Icons::get(Icons::Delete), "Bedeutung löschen", this, [this, id] {
            if (QMessageBox::question(this, "Bedeutung löschen", "Diese Bedeutung und alle zugeordneten Wörter löschen?",
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                apiClient.deleteMeaning(id);
            }
        });
        menu->popup(heading->mapToGlobal(position));
    });

    const int labelWidth = heading->fontMetrics().horizontalAdvance("Türkisch") + 2 * Theme::metric("spaceMd");
    for (const auto &language : languages) {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(Theme::metric("spaceSm"), 0, 0, 0);
        row->setSpacing(Theme::metric("spaceXs"));
        auto *name = plainLabel(QString::fromUtf8(language.name), section);
        name->setFixedWidth(labelWidth);
        name->setStyleSheet(Theme::style("color: ${textSecondary};"));
        row->addWidget(name, 0, Qt::AlignTop);
        auto *terms = new FlowLayout;
        terms->setSpacing(Theme::metric("spaceXs"));
        terms->setRowSpacing(Theme::metric("spaceTight"));
        row->addLayout(terms, 1);
        for (const auto &word : meaning.words) {
            if (word.languageCode != QLatin1StringView(language.code)) {
                continue;
            }
            auto *term = new QToolButton(section);
            term->setText(QString(word.term).replace('&', "&&"));
            term->setAccessibleName(word.term);
            term->setToolTip(word.term);
            term->setMinimumWidth(1);
            term->setCursor(Qt::PointingHandCursor);
            term->setFocusPolicy(Qt::StrongFocus);
            term->setStyleSheet(Theme::style(R"(
                QToolButton {
                    color: ${textPrimary};
                    background: ${surfaceInput};
                    border: ${borderWidth}px solid transparent;
                    padding: ${spaceTight}px ${spaceSm}px;
                }
                QToolButton:hover { background: ${stateHover}; }
                QToolButton:focus { border-color: ${borderFocus}; }
            )"));
            terms->addWidget(term);
            connect(term, &QToolButton::clicked, this, [this, word] { showWordDetails(&word); });
            term->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(term, &QWidget::customContextMenuRequested, this,
                    [this, term, word, meaningId = meaning.id](const QPoint &position) {
                auto *menu = new QMenu(term);
                menu->setAttribute(Qt::WA_DeleteOnClose);
                menu->addAction(Icons::get(Icons::Edit), "Wort bearbeiten", this,
                                [this, meaningId, word] { editWord(meaningId, word); });
                menu->addAction(Icons::get(Icons::Delete), "Wort löschen", this, [this, id = word.id] {
                    if (QMessageBox::question(this, "Wort löschen", "Dieses Wort löschen?",
                                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
                        apiClient.deleteWord(id);
                    }
                });
                menu->popup(term->mapToGlobal(position));
            });
        }
        layout->addLayout(row);
    }
    return section;
}

void LanguageView::showWordDetails(const Word *word) {
    selectedWordId = word ? word->id : 0;
    detailsTitle->setText(word ? word->term : "Kein Wort ausgewählt");
    exampleSentence->setPlainText(word && !word->exampleSentence.trimmed().isEmpty()
                                      ? word->exampleSentence : "Kein Beispielsatz angegeben.");
    explanation->setPlainText(word && !word->explanation.trimmed().isEmpty()
                                  ? word->explanation : "Keine Erklärung angegeben.");
    details->show();
}

void LanguageView::editMeaning(const int id, const QString &title) {
    const auto value = showTextInputDialog(this, id == 0 ? "Bedeutung erstellen" : "Bedeutung bearbeiten",
                                           "Titel", id == 0 ? "Erstellen" : "Speichern", title);
    if (value) {
        apiClient.saveMeaning(id, *value);
    }
}

void LanguageView::editWord(const int meaningId, Word word) {
    QDialog dialog(this);
    dialog.setWindowTitle(word.id == 0 ? "Wort hinzufügen" : "Wort bearbeiten");
    auto *form = new QFormLayout(&dialog);
    auto *language = new QComboBox(&dialog);
    for (const auto &entry : languages) {
        language->addItem(QString::fromUtf8(entry.name), QString::fromLatin1(entry.code));
    }
    if (word.id != 0) {
        language->setCurrentIndex(language->findData(word.languageCode));
    }
    auto *term = new QLineEdit(word.term, &dialog);
    auto *example = new QPlainTextEdit(word.exampleSentence, &dialog);
    auto *notes = new QPlainTextEdit(word.explanation, &dialog);
    language->setProperty("formField", true);
    term->setProperty("formField", true);
    example->setProperty("formField", true);
    notes->setProperty("formField", true);
    example->setFixedHeight(90);
    notes->setFixedHeight(110);
    form->addRow("Sprache", language);
    form->addRow("Begriff", term);
    form->addRow("Beispielsatz (optional)", example);
    form->addRow("Erklärung (optional)", notes);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    save->setEnabled(!term->text().trimmed().isEmpty());
    connect(term, &QLineEdit::textChanged, save,
            [save](const QString &text) { save->setEnabled(!text.trimmed().isEmpty()); });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    prepareFormDialog(dialog, *buttons);
    term->setFocus();

    if (execDialog(dialog) == QDialog::Accepted) {
        word.languageCode = language->currentData().toString();
        word.term = term->text().trimmed();
        word.exampleSentence = example->toPlainText().trimmed();
        word.explanation = notes->toPlainText().trimmed();
        apiClient.saveWord(meaningId, word);
    }
}
