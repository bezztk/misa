#include "TaskRelationsDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "EntryLink.h"
#include "RelationLink.h"
#include "TaskRelationRow.h"
#include "resources/Icons.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace {
using Type = TaskRelationType;
using Target = RelationTargetKind;

class AddRelationDialog final : public QDialog {
public:
    AddRelationDialog(QWidget *parent, const RelationSource source, const int id,
                      const std::vector<Task> &tasks, const QHash<QString, int> &taskNameCounts,
                      const std::vector<EntityRelation> &relations, std::function<void(int, Target, Type)> submit)
        : QDialog(parent), source(source), id(id), tasks(tasks), taskNameCounts(taskNameCounts), relations(relations) {
        setWindowTitle("Beziehung hinzufügen");
        auto *body = new QVBoxLayout(this);
        form = new QFormLayout;
        kind = new QComboBox(this);
        kind->addItem(Icons::get(Icons::Checklist), "Aufgabe", static_cast<int>(Target::Task));
        kind->addItem(Icons::get(Icons::Person), "Person", static_cast<int>(Target::Person));
        if (source == RelationSource::JournalEntry) {
            kind->addItem(Icons::get(Icons::QuillPen), "Knowledge Node", static_cast<int>(Target::DomainNode));
            kind->addItem(Icons::get(Icons::Thoughts), "Idee", static_cast<int>(Target::Idea));
            kind->addItem(Icons::get(Icons::Calendar), "Kalendereintrag", static_cast<int>(Target::CalendarEntry));
        }
        form->addRow("Zieltyp", kind);
        type = new QComboBox(this);
        type->addItem("Übergeordnete Aufgabe auswählen", static_cast<int>(Type::PartOf));
        type->addItem("Abhängigkeit hinzufügen", static_cast<int>(Type::DependsOn));
        type->addItem("Bevorzugten Vorgänger hinzufügen", static_cast<int>(Type::ShouldFollow));
        type->addItem("Verwandte Aufgabe hinzufügen", static_cast<int>(Type::RelatesTo));
        form->addRow("Beziehung", type);
        form->setRowVisible(type, source == RelationSource::Task);
        search = new QLineEdit(this);
        search->setPlaceholderText("Aufgaben suchen");
        form->addRow("Suche", search);
        target = new QComboBox(this);
        target->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        target->setMinimumContentsLength(25);
        form->addRow("Auswahl", target);
        body->addLayout(form);

        status = new QLabel(this);
        status->setWordWrap(true);
        status->hide();
        body->addWidget(status);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
        buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
        add = buttons->addButton("Hinzufügen", QDialogButtonBox::AcceptRole);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(kind, &QComboBox::currentIndexChanged, this, [this] {
            form->setRowVisible(type, this->source == RelationSource::Task && selectedTarget() == Target::Task);
            search->setPlaceholderText(selectedTarget() == Target::Task ? "Aufgaben suchen"
                : selectedTarget() == Target::Person ? "Personen suchen" : "Namen suchen");
            target->setCurrentIndex(-1);
            renderTargets();
        });
        connect(type, &QComboBox::currentIndexChanged, this, [this] { renderTargets(); });
        connect(search, &QLineEdit::textChanged, this, [this] { renderTargets(); });
        connect(target, &QComboBox::currentIndexChanged, this, [this] { updateActions(); });
        connect(buttons, &QDialogButtonBox::accepted, this, [this, submit = std::move(submit)] {
            setStatus({});
            submit(target->currentData().toInt(), selectedTarget(), selectedType());
        });
        prepareFormDialog(*this, *buttons);
    }

    void setTasksReady(const bool ready, const bool failed) {
        tasksReady = ready;
        taskLoadFailed = failed;
        renderTargets();
    }

    void setPersons(std::optional<std::vector<Person>> received) {
        personsReady = received.has_value();
        if (received) {
            persons = std::move(*received);
            std::ranges::sort(persons, {}, &Person::listName);
        }
        renderTargets();
    }

    void setAdditionalTargets(std::optional<std::vector<RelationTarget>> received) {
        additionalTargetsReady = received.has_value();
        if (received) {
            additionalTargets = std::move(*received);
        }
        renderTargets();
    }

    void setAvailable(const bool available) {
        this->available = available;
        updateActions();
    }

    void setStatus(const QString &message) {
        status->setText(message);
        status->setVisible(!message.isEmpty());
    }

    void renderTargets() {
        const QSignalBlocker blocker(target);
        const auto previous = target->currentData();
        target->clear();
        switch (selectedTarget()) {
            case Target::Task: renderTaskTargets(); break;
            case Target::Person: renderPersonTargets(); break;
            default: renderAdditionalTargets(); break;
        }
        target->setCurrentIndex(previous.isValid() ? target->findData(previous) : -1);
        updateActions();
    }

private:
    Target selectedTarget() const {
        return static_cast<Target>(kind->currentData().toInt());
    }

    Type selectedType() const {
        return source == RelationSource::Task && selectedTarget() == Target::Task
            ? static_cast<Type>(type->currentData().toInt()) : Type::RelatesTo;
    }

    bool alreadyLinked(const int id) const {
        return std::ranges::any_of(relations, [&](const EntityRelation &relation) {
            return relation.targetKind == selectedTarget() && relation.type == selectedType() && relation.targetId == id;
        });
    }

    void renderTaskTargets() {
        if (!tasksReady) {
            target->setPlaceholderText(taskLoadFailed ? "Aufgaben konnten nicht geladen werden." : "Aufgaben werden geladen …");
            return;
        }
        const QString query = search->text().trimmed();
        for (const Task &task : tasks) {
            if ((source == RelationSource::Task && task.id == id) || alreadyLinked(task.id)) {
                continue;
            }
            QString label = task.name;
            if (!task.domainNodeName.isEmpty()) {
                label += " – " + task.domainNodeName;
            }
            if (taskNameCounts.value(task.name) > 1) {
                label += QStringLiteral(" (#%1)").arg(task.id);
            }
            if (label.contains(query, Qt::CaseInsensitive)) {
                target->addItem(label, task.id);
            }
        }
        target->setPlaceholderText(target->count() > 0 ? "Aufgabe auswählen" : "Keine passenden Aufgaben");
    }

    void renderPersonTargets() {
        if (!personsReady.value_or(false)) {
            target->setPlaceholderText(personsReady ? "Personen konnten nicht geladen werden." : "Personen werden geladen …");
            return;
        }
        const QString query = search->text().trimmed();
        const QIcon icon = Icons::get(Icons::Person);
        QHash<QString, int> nameCounts;
        for (const Person &person : persons) {
            ++nameCounts[person.listName()];
        }
        for (const Person &person : persons) {
            const QString name = person.listName();
            if (alreadyLinked(person.id) || !name.contains(query, Qt::CaseInsensitive)) {
                continue;
            }
            const QString label = nameCounts.value(name) > 1 ? QStringLiteral("%1 (#%2)").arg(name).arg(person.id) : name;
            target->addItem(icon, label, person.id);
        }
        target->setPlaceholderText(target->count() > 0 ? "Person auswählen" : "Keine passenden Personen");
    }

    void renderAdditionalTargets() {
        if (!additionalTargetsReady.value_or(false)) {
            target->setPlaceholderText(additionalTargetsReady ? "Ziele konnten nicht geladen werden."
                                                               : "Ziele werden geladen …");
            return;
        }
        const auto selectedKind = selectedTarget();
        const QString query = search->text().trimmed();
        QHash<QString, int> nameCounts;
        for (const auto &candidate : additionalTargets) {
            if (candidate.kind == selectedKind) {
                ++nameCounts[candidate.name];
            }
        }
        for (const auto &candidate : additionalTargets) {
            if (candidate.kind == selectedKind && !alreadyLinked(candidate.id)
                && candidate.name.contains(query, Qt::CaseInsensitive)) {
                const auto label = nameCounts.value(candidate.name) > 1
                    ? QStringLiteral("%1 (#%2)").arg(candidate.name).arg(candidate.id) : candidate.name;
                target->addItem(kind->itemIcon(kind->currentIndex()), label, candidate.id);
            }
        }
        target->setPlaceholderText(target->count() > 0 ? "Ziel auswählen" : "Keine passenden Ziele");
    }

    void updateActions() {
        const auto selectedKind = selectedTarget();
        const bool canAdd = available && (selectedKind == Target::Task ? tasksReady
            : selectedKind == Target::Person ? personsReady.value_or(false) : additionalTargetsReady.value_or(false));
        kind->setEnabled(available);
        type->setEnabled(canAdd);
        search->setEnabled(canAdd);
        target->setEnabled(canAdd && target->count() > 0);
        add->setEnabled(canAdd && target->currentIndex() >= 0);
    }

    const RelationSource source;
    const int id;
    const std::vector<Task> &tasks;
    const QHash<QString, int> &taskNameCounts;
    const std::vector<EntityRelation> &relations;
    std::vector<Person> persons;
    std::vector<RelationTarget> additionalTargets;
    QFormLayout *form;
    QComboBox *kind;
    QComboBox *type;
    QLineEdit *search;
    QComboBox *target;
    QLabel *status;
    QPushButton *add;
    bool tasksReady = false;
    bool taskLoadFailed = false;
    std::optional<bool> personsReady;
    std::optional<bool> additionalTargetsReady;
    bool available = true;
};

class RelationsDialog final : public QDialog {
public:
    RelationsDialog(QWidget *parent, ApiClient &apiClient, const RelationSource source,
                    const int entityId, const QString &name)
        : QDialog(parent), apiClient(apiClient), source(source), entityId(entityId) {
        setWindowTitle("Beziehungen verwalten – " + name);
        auto *body = new QVBoxLayout(this);
        relationArea = new QScrollArea(this);
        relationArea->setAccessibleName("Bestehende Beziehungen");
        relationArea->setFrameShape(QFrame::NoFrame);
        relationArea->setStyleSheet(Theme::style(Theme::transparentScrollArea));
        relationArea->setWidgetResizable(true);
        relationArea->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        relationArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        relationArea->viewport()->setAutoFillBackground(false);
        auto *rows = new QWidget(relationArea);
        relationRows = new QVBoxLayout(rows);
        relationRows->setContentsMargins(0, 0, 0, 0);
        relationRows->setSpacing(Theme::metric("spaceTight"));
        relationRows->setAlignment(Qt::AlignTop);
        relationArea->setWidget(rows);
        rows->setAutoFillBackground(false);
        relationArea->hide();
        body->addWidget(relationArea);

        status = new QLabel(this);
        status->setWordWrap(true);
        auto textFont = status->font();
        textFont.setPixelSize(Theme::metric("fontTitle"));
        status->setFont(textFont);
        body->addWidget(status);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
        buttons->button(QDialogButtonBox::Close)->setText("Schließen");
        openAddDialog = buttons->addButton("Beziehung hinzufügen", QDialogButtonBox::AcceptRole);
        openAddDialog->setIcon(Icons::get(Icons::Add, Theme::color("textOnAction")));
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(buttons, &QDialogButtonBox::accepted, this, [this] { showAddDialog(); });

        prepareFormDialog(*this, *buttons, 580);
        loadRelations();
        connect(&apiClient, &ApiClient::taskReceived, this, [this](const std::vector<Task> &received) {
            setTasks(received);
        });
        apiClient.getTasks(*this, [this](std::optional<std::vector<Task>> received) {
            if (received) {
                setTasks(std::move(*received));
            } else {
                taskLoadFailed = true;
                if (addDialog) {
                    addDialog->setTasksReady(tasksReady, taskLoadFailed);
                }
            }
        });
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QDialog::resizeEvent(event);
        if (event->oldSize().width() != event->size().width()) {
            QTimer::singleShot(0, this, [this] { fitContents(); });
        }
    }

private:
    void showAddDialog() {
        AddRelationDialog dialog(this, source, entityId, tasks, taskNameCounts, relations,
            [this](const int targetId, const Target kind, const Type type) { addRelation(targetId, kind, type); });
        connect(this, &QDialog::finished, &dialog, &QDialog::reject);
        addDialog = &dialog;
        dialog.setTasksReady(tasksReady, taskLoadFailed);
        apiClient.getPersons(dialog, [&dialog](auto received) { dialog.setPersons(std::move(received)); });
        if (source == RelationSource::JournalEntry) {
            apiClient.getAdditionalJournalRelationTargets(dialog, [&dialog](auto received) {
                dialog.setAdditionalTargets(std::move(received));
            });
        }
        updateActions();
        execDialog(dialog);
        addDialog = nullptr;
        updateActions();
    }

    void updateActions() {
        const bool available = !busy && relationsReady;
        openAddDialog->setEnabled(available && !addDialog);
        relationArea->setEnabled(available && !addDialog);
        if (addDialog) {
            addDialog->setAvailable(available);
        }
    }

    void setTasks(std::vector<Task> received) {
        tasks = std::move(received);
        tasksReady = true;
        taskNameCounts.clear();
        for (const Task &task : tasks) {
            ++taskNameCounts[task.name];
        }
        std::ranges::sort(tasks, {}, &Task::name);
        if (addDialog) {
            addDialog->setTasksReady(tasksReady, taskLoadFailed);
        }
        if (relationsReady) {
            renderRelations();
            fitContents();
        }
    }

    void renderRelations() {
        while (auto *item = relationRows->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        for (const EntityRelation &relation : relations) {
            auto *row = new QWidget(relationArea->widget());
            auto *layout = new QHBoxLayout(row);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(Theme::metric("spaceSm"));
            if (source == RelationSource::JournalEntry || relation.targetKind == Target::Person) {
                layout->addWidget(createRelationLink(apiClient, relation, row), 0, Qt::AlignVCenter);
                layout->addStretch(1);
            } else {
                const auto task = std::ranges::find(tasks, relation.targetId, &Task::id);
                auto *content = task == tasks.end() ? nullptr
                    : createTaskRelationRow(apiClient, *task, relation.type, TaskRelationRowSize::Expanded, row);
                if (!content) {
                    delete row;
                    continue;
                }
                layout->addWidget(content, 1);
            }
            if (relationRows->count() > 0) {
                auto *separator = new QFrame(relationArea->widget());
                separator->setFixedHeight(Theme::metric("borderWidth"));
                separator->setStyleSheet(Theme::style("background: ${borderSubtle};"));
                relationRows->addWidget(separator);
                separator->show();
            }

            auto *remove = createRemoveButton(row, "Beziehung entfernen – " + relation.targetName);
            connect(remove, &QToolButton::clicked, this, [this, id = relation.id] { removeRelation(id); });
            layout->addWidget(remove, 0, Qt::AlignVCenter);
            relationRows->addWidget(row);
            row->show();
        }
        relationArea->setVisible(relationRows->count() > 0);
    }

    void fitContents() {
        if (!relationArea->isHidden()) {
            const int maxHeight = screen()->availableGeometry().height() / 3;
            relationArea->setFixedHeight(qMin(relationRows->sizeHint().height(), maxHeight));
        }
        setFixedHeight(layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(width())
                                                      : layout()->sizeHint().height());
    }

    void loadRelations(const QString &message = {}) {
        busy = true;
        if (!relationsReady) {
            status->setText("Beziehungen werden geladen …");
            status->show();
            fitContents();
        }
        updateActions();
        apiClient.getRelations(source, entityId, *this, [this, message](auto received) {
            busy = false;
            relationsReady = received.has_value();
            if (received) {
                relations = std::move(*received);
                renderRelations();
                status->setText(message.isEmpty() && relations.empty()
                    ? QStringLiteral("Keine Beziehungen vorhanden") : message);
                status->setVisible(!status->text().isEmpty());
                if (addDialog) {
                    addDialog->renderTargets();
                    addDialog->setStatus(message);
                }
            } else {
                status->setText("Beziehungen konnten nicht geladen werden.");
                status->show();
                if (addDialog) {
                    addDialog->setStatus(status->text());
                }
            }
            updateActions();
            fitContents();
        });
    }

    void addRelation(const int targetId, const Target kind, const Type type) {
        busy = true;
        updateActions();
        apiClient.createRelation(source, entityId, targetId, kind, type, *this,
            [this](const int code) {
                if (code == 201) {
                    if (addDialog) {
                        addDialog->accept();
                    }
                    loadRelations();
                } else if (code == 409) {
                    loadRelations("Diese Beziehung besteht bereits.");
                } else {
                    loadRelations("Die Beziehung konnte nicht hinzugefügt werden.");
                }
            });
    }

    void removeRelation(const int id) {
        busy = true;
        updateActions();
        apiClient.deleteRelation(source, entityId, id, *this, [this](const int code) {
            loadRelations(code == 204 ? QString{} : QStringLiteral("Die Beziehung konnte nicht entfernt werden."));
        });
    }

    ApiClient &apiClient;
    const RelationSource source;
    const int entityId;
    QScrollArea *relationArea;
    QVBoxLayout *relationRows;
    QLabel *status;
    QPushButton *openAddDialog;
    AddRelationDialog *addDialog = nullptr;
    std::vector<Task> tasks;
    std::vector<EntityRelation> relations;
    QHash<QString, int> taskNameCounts;
    bool busy = false;
    bool tasksReady = false;
    bool taskLoadFailed = false;
    bool relationsReady = false;
};
}

void showRelationsDialog(
    QWidget *parent, ApiClient &apiClient, const RelationSource source, const int id, const QString &name
) {
    RelationsDialog dialog(parent, apiClient, source, id, name);
    execDialog(dialog);
}
