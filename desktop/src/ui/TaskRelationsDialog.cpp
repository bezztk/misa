#include "TaskRelationsDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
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
using Target = TaskRelationTarget;

class AddTaskRelationDialog final : public QDialog {
public:
    AddTaskRelationDialog(QWidget *parent, const int taskId, const std::vector<Task> &tasks,
                          const QHash<QString, int> &taskNameCounts, const std::vector<TaskRelation> &relations,
                          std::function<void(int, Target, Type)> submit)
        : QDialog(parent), taskId(taskId), tasks(tasks), taskNameCounts(taskNameCounts), relations(relations) {
        setWindowTitle("Beziehung hinzufügen");
        auto *body = new QVBoxLayout(this);
        form = new QFormLayout;
        kind = new QComboBox(this);
        kind->addItem(Icons::get(Icons::Checklist), "Aufgabe", static_cast<int>(Target::Task));
        kind->addItem(Icons::get(Icons::Person), "Person", static_cast<int>(Target::Person));
        form->addRow("Zieltyp", kind);
        type = new QComboBox(this);
        type->addItem("Übergeordnete Aufgabe auswählen", static_cast<int>(Type::PartOf));
        type->addItem("Abhängigkeit hinzufügen", static_cast<int>(Type::DependsOn));
        type->addItem("Bevorzugten Vorgänger hinzufügen", static_cast<int>(Type::ShouldFollow));
        type->addItem("Verwandte Aufgabe hinzufügen", static_cast<int>(Type::RelatesTo));
        form->addRow("Beziehung", type);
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
            const bool person = isPerson();
            form->setRowVisible(type, !person);
            search->setPlaceholderText(person ? "Personen suchen" : "Aufgaben suchen");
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
        if (isPerson()) {
            renderPersonTargets();
        } else {
            renderTaskTargets();
        }
        target->setCurrentIndex(previous.isValid() ? target->findData(previous) : -1);
        updateActions();
    }

private:
    Target selectedTarget() const {
        return static_cast<Target>(kind->currentData().toInt());
    }

    bool isPerson() const {
        return selectedTarget() == Target::Person;
    }

    Type selectedType() const {
        return isPerson() ? Type::RelatesTo : static_cast<Type>(type->currentData().toInt());
    }

    bool alreadyLinked(const int id) const {
        return std::ranges::any_of(relations, [&](const TaskRelation &relation) {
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
            if (task.id == taskId || alreadyLinked(task.id)) {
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

    void updateActions() {
        const bool canAdd = available && (isPerson() ? personsReady.value_or(false) : tasksReady);
        kind->setEnabled(available);
        type->setEnabled(canAdd);
        search->setEnabled(canAdd);
        target->setEnabled(canAdd && target->count() > 0);
        add->setEnabled(canAdd && target->currentIndex() >= 0);
    }

    const int taskId;
    const std::vector<Task> &tasks;
    const QHash<QString, int> &taskNameCounts;
    const std::vector<TaskRelation> &relations;
    std::vector<Person> persons;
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
    bool available = true;
};

class TaskRelationsDialog final : public QDialog {
public:
    TaskRelationsDialog(QWidget *parent, ApiClient &apiClient, const int taskId, const QString &taskName)
        : QDialog(parent), apiClient(apiClient), taskId(taskId) {
        setWindowTitle("Beziehungen verwalten – " + taskName);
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
        AddTaskRelationDialog dialog(this, taskId, tasks, taskNameCounts, relations,
            [this](const int targetId, const Target kind, const Type type) { addRelation(targetId, kind, type); });
        connect(this, &QDialog::finished, &dialog, &QDialog::reject);
        addDialog = &dialog;
        dialog.setTasksReady(tasksReady, taskLoadFailed);
        apiClient.getPersons(dialog, [&dialog](auto received) { dialog.setPersons(std::move(received)); });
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
        for (const TaskRelation &relation : relations) {
            auto *row = new QWidget(relationArea->widget());
            auto *layout = new QHBoxLayout(row);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(Theme::metric("spaceSm"));
            if (relation.targetKind == Target::Person) {
                auto *icon = new QLabel(row);
                icon->setPixmap(Icons::get(Icons::Person).pixmap(Theme::iconSize("iconAction"), row->devicePixelRatioF()));
                auto *name = new QLabel(relation.targetName, row);
                name->setTextFormat(Qt::PlainText);
                name->setWordWrap(true);
                layout->addWidget(icon, 0, Qt::AlignVCenter);
                layout->addWidget(name, 1);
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
        apiClient.getTaskRelations(taskId, *this, [this, message](auto received) {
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
        apiClient.createTaskRelation(taskId, targetId, kind, type, *this,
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
        apiClient.deleteTaskRelation(taskId, id, *this, [this](const int code) {
            loadRelations(code == 204 ? QString{} : QStringLiteral("Die Beziehung konnte nicht entfernt werden."));
        });
    }

    ApiClient &apiClient;
    const int taskId;
    QScrollArea *relationArea;
    QVBoxLayout *relationRows;
    QLabel *status;
    QPushButton *openAddDialog;
    AddTaskRelationDialog *addDialog = nullptr;
    std::vector<Task> tasks;
    std::vector<TaskRelation> relations;
    QHash<QString, int> taskNameCounts;
    bool busy = false;
    bool tasksReady = false;
    bool taskLoadFailed = false;
    bool relationsReady = false;
};
}

void showTaskRelationsDialog(
    QWidget *parent, ApiClient &apiClient, const int taskId, const QString &taskName
) {
    TaskRelationsDialog dialog(parent, apiClient, taskId, taskName);
    execDialog(dialog);
}
