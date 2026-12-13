#include "SelfImageView.h"

#include "CommentUi.h"
#include "DialogUtils.h"
#include "ExpansionButton.h"
#include "Theme.h"
#include "VersionHistoryDialog.h"
#include "resources/Icons.h"
#include "../api/ApiClient.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QVBoxLayout>

#include <functional>
#include <utility>

namespace {

using Kind = SelfImageView::EntryKind;
using EntryGroups = QHash<int, QList<QJsonObject>>;

struct EntryLabels {
    QString kind;
    QString noun;
    QString create;
};

const EntryLabels &labels(Kind kind) {
    static const EntryLabels principle{"principle", "Prinzip", "Prinzip erstellen"};
    static const EntryLabels rule{"rule", "Regel", "Regel erstellen"};
    static const EntryLabels boundary{"boundary", "Grenze", "Grenze erstellen"};
    switch (kind) {
        case Kind::Principle: return principle;
        case Kind::Rule: return rule;
        case Kind::Boundary: return boundary;
    }
    Q_UNREACHABLE();
}

QString displayName(const QJsonObject &entry, Kind kind) {
    return entry[kind == Kind::Principle ? "name" : "statement"].toString();
}

bool isArchived(const QJsonObject &entry) {
    return entry["archived"].toBool();
}

QString markedName(const QJsonObject &entry, Kind kind) {
    const auto name = displayName(entry, kind);
    return isArchived(entry) ? name + " (archiviert)" : name;
}

QLabel *textLabel(const QString &text, QWidget *parent, const char *style = "") {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setStyleSheet(Theme::style(style));
    return label;
}

EntryGroups groupEntries(const QJsonArray &entries, bool includeArchived) {
    EntryGroups groups;
    for (const auto &value : entries) {
        const auto entry = value.toObject();
        if (includeArchived || !isArchived(entry)) {
            groups[entry["principle_id"].toInt()].append(entry);
        }
    }
    return groups;
}

QString entryPath(int id) {
    return QStringLiteral("/%1").arg(id);
}

class EntryForm final : public QDialog {
public:
    EntryForm(Kind kind, const QJsonObject &entry, const QJsonArray &principles, QWidget *parent)
        : QDialog(parent), kind(kind) {
        const bool creating = !entry.contains("entity_id");
        setWindowTitle(creating ? labels(kind).create : labels(kind).noun + " bearbeiten");
        auto *layout = new QVBoxLayout(this);
        auto *fields = new QFormLayout;
        layout->addLayout(fields);

        if (kind == Kind::Principle) {
            nameEdit = new QLineEdit(entry["name"].toString(), this);
            fields->addRow("&Name", nameEdit);
            addText(*fields, entry, "description", "&Beschreibung", 96);
        } else {
            addText(*fields, entry, "statement", "&Formulierung", 96);
            principle = new QComboBox(this);
            principle->addItem("Ohne Prinzip", 0);
            for (const auto &value : principles) {
                const auto option = value.toObject();
                principle->addItem(markedName(option, Kind::Principle), option["entity_id"].toInt());
            }
            principle->setCurrentIndex(qMax(0, principle->findData(entry["principle_id"].toInt())));
            fields->addRow("&Prinzip", principle);
            if (kind == Kind::Boundary) {
                addText(*fields, entry, "initial_response", "&Erste Überschreitung", 70);
                addText(*fields, entry, "repeated_response", "&Wiederholte Überschreitung", 70);
            }
        }

        message = textLabel({}, this, "color: ${textSecondary};");
        message->hide();
        layout->addWidget(message);
        buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        prepareFormDialog(*this, *buttons, 520);
        if (creating) buttons->button(QDialogButtonBox::Save)->setText("Erstellen");
    }

    QJsonObject values() const {
        QJsonObject result{{"kind", labels(kind).kind}};
        if (nameEdit) result["name"] = nameEdit->text().trimmed();
        if (principle) {
            const int id = principle->currentData().toInt();
            result["principle_id"] = id ? QJsonValue(id) : QJsonValue(QJsonValue::Null);
        }
        for (auto editor = textEdits.cbegin(); editor != textEdits.cend(); ++editor) {
            result[editor.key()] = editor.value()->toPlainText().trimmed();
        }
        return result;
    }

    void showMessage(const QString &text) {
        message->setText(text);
        message->setVisible(!text.isEmpty());
    }

    QDialogButtonBox *buttons;

private:
    void addText(QFormLayout &layout, const QJsonObject &entry, const QString &key,
                 const QString &label, int height) {
        auto *editor = new QPlainTextEdit(entry[key].toString(), this);
        editor->setMinimumHeight(height);
        editor->setTabChangesFocus(true);
        layout.addRow(label, editor);
        textEdits.insert(key, editor);
    }

    Kind kind;
    QLabel *message;
    QLineEdit *nameEdit = nullptr;
    QComboBox *principle = nullptr;
    QHash<QString, QPlainTextEdit *> textEdits;
};

}

class PrinciplesSection final : public QWidget {
public:
    explicit PrinciplesSection(ApiClient &apiClient, QWidget *parent);
    void refresh(std::function<void()> afterLoad = {});
    void create(Kind kind);
    void toggleArchived();

private:
    void render();
    void addPrinciple(QVBoxLayout &layout, const QJsonObject &entry,
                      const QList<QJsonObject> &rules, const QList<QJsonObject> &boundaries);
    void addEntries(QVBoxLayout &layout, Kind kind, const QList<QJsonObject> &entries);
    void connectEntryMenu(QWidget &row, Kind kind, const QJsonObject &entry);
    void openEntryMenu(Kind kind, const QJsonObject &entry, const QPoint &position);
    void openForm(Kind kind, const QJsonObject &entry = {});
    void remove(Kind kind, int id);
    void changeArchive(int id, bool archived);
    void showMessage(const QString &text);

    ApiClient &apiClient;
    QLabel *message;
    QScrollArea *scroll;
    QJsonObject entries;
    QSet<int> collapsed;
    unsigned listRequest = 0;
    bool includeArchived = false;
};

PrinciplesSection::PrinciplesSection(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    message = textLabel({}, this, "color: ${textSecondary};");
    message->setMargin(Theme::metric("spaceLg"));
    message->hide();
    layout->addWidget(message);
    scroll = new QScrollArea(this);
    scroll->setAccessibleName("Prinzipien, Regeln und Grenzen");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(scroll, 1);
}

void PrinciplesSection::refresh(std::function<void()> afterLoad) {
    const auto request = ++listRequest;
    if (entries.isEmpty()) showMessage("Selbstbild wird geladen …");
    apiClient.requestSelfImage({}, "GET", {}, *this,
        [this, request, afterLoad = std::move(afterLoad)](bool ok, int, const QJsonDocument &response) {
            if (request != listRequest) return;
            if (!ok || !response.isObject()) {
                showMessage("Das Selbstbild konnte nicht geladen werden.");
                return;
            }
            showMessage({});
            if (entries != response.object()) {
                entries = response.object();
                render();
            }
            if (afterLoad) afterLoad();
        });
}

void PrinciplesSection::create(Kind kind) {
    refresh([this, kind] { openForm(kind); });
}

void PrinciplesSection::toggleArchived() {
    includeArchived = !includeArchived;
    if (!entries.isEmpty()) render();
    refresh();
}

void PrinciplesSection::render() {
    const auto principles = entries["principles"].toArray();
    const auto rules = groupEntries(entries["rules"].toArray(), includeArchived);
    const auto boundaries = groupEntries(entries["boundaries"].toArray(), includeArchived);
    const int position = scroll->verticalScrollBar()->value();
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    const int margin = Theme::metric("spaceLg");
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->setAlignment(Qt::AlignTop);
    layout->setSpacing(Theme::metric("spaceMd"));

    layout->addWidget(textLabel("Prinzipien, Regeln und Grenzen", content,
        "font-size: ${fontSection}px; font-weight: ${fontWeightEmphasis};"));
    if (includeArchived) {
        layout->addWidget(textLabel("Archivierte Einträge werden angezeigt", content, "color: ${textSecondary};"));
    }

    bool hasEntries = false;
    for (const auto &value : principles) {
        const auto entry = value.toObject();
        const int id = entry["entity_id"].toInt();
        const auto principleRules = rules.value(id);
        const auto principleBoundaries = boundaries.value(id);
        if (isArchived(entry) && !includeArchived && principleRules.isEmpty() && principleBoundaries.isEmpty()) continue;
        addPrinciple(*layout, entry, principleRules, principleBoundaries);
        hasEntries = true;
    }

    if (rules.contains(0) || boundaries.contains(0)) {
        layout->addWidget(textLabel("Ohne Prinzip", content, "font-weight: ${fontWeightEmphasis};"));
        auto *unassigned = new QVBoxLayout;
        unassigned->setContentsMargins(Theme::metric("spaceXl"), 0, 0, 0);
        unassigned->setSpacing(Theme::metric("spaceSm"));
        layout->addLayout(unassigned);
        addEntries(*unassigned, Kind::Rule, rules.value(0));
        addEntries(*unassigned, Kind::Boundary, boundaries.value(0));
    } else if (!hasEntries) {
        layout->addWidget(textLabel("Über das Kontextmenü von „Selbstbild“ kannst du Einträge erstellen.",
                                    content, "color: ${textSecondary};"));
    }

    if (auto *previous = scroll->takeWidget()) previous->deleteLater();
    scroll->setWidget(content);
    scroll->verticalScrollBar()->setValue(position);
}

void PrinciplesSection::addPrinciple(QVBoxLayout &layout, const QJsonObject &entry,
                                     const QList<QJsonObject> &rules, const QList<QJsonObject> &boundaries) {
    const int id = entry["entity_id"].toInt();
    auto *header = new QWidget(layout.parentWidget());
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(Theme::metric("spaceXs"));
    auto *toggle = new ExpansionButton(displayName(entry, Kind::Principle), !collapsed.contains(id), header);
    headerLayout->addWidget(toggle, 0, Qt::AlignTop);
    headerLayout->addWidget(textLabel(markedName(entry, Kind::Principle), header,
                                      "font-weight: ${fontWeightEmphasis};"), 1);
    layout.addWidget(header);
    connectEntryMenu(*header, Kind::Principle, entry);

    auto *body = new QWidget(layout.parentWidget());
    auto *bodyLayout = new QVBoxLayout(body);
    bodyLayout->setSpacing(Theme::metric("spaceSm"));
    bodyLayout->setContentsMargins(toggle->width() + headerLayout->spacing(), 0, 0, 0);
    const auto description = entry["description"].toString();
    if (!description.isEmpty()) bodyLayout->addWidget(textLabel(description, body, "color: ${textSecondary};"));
    addEntries(*bodyLayout, Kind::Rule, rules);
    addEntries(*bodyLayout, Kind::Boundary, boundaries);
    layout.addWidget(body);
    body->setVisible(toggle->isChecked());
    connect(toggle, &QToolButton::toggled, body, [this, body, id](bool expanded) {
        if (expanded) collapsed.remove(id);
        else collapsed.insert(id);
        body->setVisible(expanded);
    });
}

void PrinciplesSection::addEntries(QVBoxLayout &layout, Kind kind, const QList<QJsonObject> &items) {
    if (items.isEmpty()) return;
    layout.addWidget(textLabel(kind == Kind::Rule ? "Regeln" : "Grenzen", layout.parentWidget(),
                               "color: ${textSecondary}; font-weight: ${fontWeightEmphasis};"));
    for (const auto &entry : items) {
        auto *row = new QWidget(layout.parentWidget());
        auto *rowLayout = new QVBoxLayout(row);
        rowLayout->setContentsMargins(Theme::metric("spaceLg"), 0, 0, 0);
        rowLayout->setSpacing(Theme::metric("spaceXs"));
        rowLayout->addWidget(textLabel(markedName(entry, kind), row));
        if (kind == Kind::Boundary) {
            const auto addResponse = [row, rowLayout, &entry](const QString &key, const QString &title) {
                const auto response = entry[key].toString();
                if (response.isEmpty()) return;
                auto *label = textLabel(title + " · " + response, row, "color: ${textSecondary};");
                label->setIndent(Theme::metric("spaceLg"));
                rowLayout->addWidget(label);
            };
            addResponse("initial_response", "Erste Überschreitung");
            addResponse("repeated_response", "Wiederholte Überschreitung");
        }
        layout.addWidget(row);
        connectEntryMenu(*row, kind, entry);
    }
}

void PrinciplesSection::connectEntryMenu(QWidget &row, Kind kind, const QJsonObject &entry) {
    row.setAccessibleName(markedName(entry, kind));
    row.setContextMenuPolicy(Qt::CustomContextMenu);
    row.setFocusPolicy(Qt::StrongFocus);
    connect(&row, &QWidget::customContextMenuRequested, this, [this, &row, kind, entry](const QPoint &position) {
        openEntryMenu(kind, entry, row.mapToGlobal(position));
    });
}

void PrinciplesSection::openEntryMenu(Kind kind, const QJsonObject &entry, const QPoint &position) {
    const int id = entry["entity_id"].toInt();
    const bool archived = isArchived(entry);
    const auto title = kind == Kind::Principle ? displayName(entry, kind) : labels(kind).noun;
    QMenu menu(this);
    if (kind == Kind::Principle) {
        menu.addAction(Icons::get(Icons::Add), labels(Kind::Rule).create, this, [this, id] {
            openForm(Kind::Rule, {{"principle_id", id}});
        });
        menu.addAction(Icons::get(Icons::Add), labels(Kind::Boundary).create, this, [this, id] {
            openForm(Kind::Boundary, {{"principle_id", id}});
        });
        menu.addSeparator();
    }
    menu.addAction(Icons::get(Icons::Edit), "Bearbeiten", this, [this, kind, entry] { openForm(kind, entry); });
    menu.addAction(Icons::get(Icons::Comments), "Kommentare", this, [this, id, title] {
        apiClient.getEntityComments(id, *this, [this, id, title](std::vector<Comment> comments) {
            showCommentsDialog(this, apiClient, id, "Kommentare – " + title, comments);
        });
    });
    menu.addAction(Icons::get(Icons::VersionHistory), "Versionshistorie", this, [this, id, title] {
        showVersionHistoryDialog(this, apiClient, id, "Versionshistorie – " + title);
    });
    menu.addSeparator();
    menu.addAction(archived ? "Wiederherstellen" : "Archivieren", this, [this, id, archived] {
        changeArchive(id, !archived);
    });
    menu.addAction(Icons::get(Icons::Delete), "Löschen", this, [this, kind, id] { remove(kind, id); });
    menu.exec(position);
}

void PrinciplesSection::openForm(Kind kind, const QJsonObject &entry) {
    const int id = entry["entity_id"].toInt();
    EntryForm form(kind, entry, entries["principles"].toArray(), this);
    connect(form.buttons, &QDialogButtonBox::accepted, &form, [this, &form, kind, id] {
        const auto values = form.values();
        if (displayName(values, kind).isEmpty()) {
            form.showMessage(kind == Kind::Principle ? "Bitte gib einen Namen ein." : "Bitte gib eine Formulierung ein.");
            return;
        }
        form.showMessage({});
        form.buttons->setEnabled(false);
        apiClient.requestSelfImage(id ? entryPath(id) : QString{}, id ? "PUT" : "POST", values, *this,
            [this, dialog = QPointer(&form)](bool ok, int status, const QJsonDocument &) {
                if (ok) {
                    if (dialog) dialog->accept();
                    refresh();
                } else if (dialog) {
                    dialog->buttons->setEnabled(true);
                    dialog->showMessage(status == 409 ? "Das ausgewählte Prinzip ist nicht mehr verfügbar."
                                                      : "Der Eintrag konnte nicht gespeichert werden.");
                }
            });
    });
    execDialog(form);
}

void PrinciplesSection::remove(Kind kind, int id) {
    const auto title = labels(kind).noun + " löschen";
    const auto question = kind == Kind::Principle
        ? QStringLiteral("Möchtest du das Prinzip löschen? Zugeordnete Regeln und Grenzen bleiben ohne Prinzip erhalten.")
        : QStringLiteral("Möchtest du diesen Eintrag löschen?");
    if (QMessageBox::question(this, title, question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes) return;

    apiClient.requestSelfImage(entryPath(id), "DELETE", {}, *this, [this, id](bool ok, int status, const QJsonDocument &) {
        if (!ok) QMessageBox::warning(this, "Selbstbild", "Der Eintrag konnte nicht gelöscht werden.");
        if (ok || status == 404) {
            collapsed.remove(id);
            refresh();
        }
    });
}

void PrinciplesSection::changeArchive(int id, bool archived) {
    apiClient.requestSelfImage(entryPath(id) + "/archive", "PUT", {{"archived", archived}}, *this,
        [this](bool ok, int status, const QJsonDocument &) {
            if (!ok) QMessageBox::warning(this, "Selbstbild", "Der Archivstatus konnte nicht geändert werden.");
            if (ok || status == 404) refresh();
        });
}

void PrinciplesSection::showMessage(const QString &text) {
    message->setText(text);
    message->setVisible(!text.isEmpty());
}

SelfImageView::SelfImageView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), principles(new PrinciplesSection(apiClient, this)) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(principles);
}

void SelfImageView::refresh() { principles->refresh(); }
void SelfImageView::create(EntryKind kind) { principles->create(kind); }
void SelfImageView::toggleArchived() { principles->toggleArchived(); }
