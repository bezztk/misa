#include "TaskRelationsDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {
using Type = TaskRelationType;

struct RelationGroup {
    Type type;
    const char *name;
    const char *addLabel = nullptr;
};

constexpr RelationGroup groups[]{
    {Type::PartOf, "Übergeordnete Aufgaben", "Übergeordnete Aufgabe auswählen"},
    {Type::Contains, "Teilaufgaben"},
    {Type::DependsOn, "Abhängigkeiten", "Abhängigkeit hinzufügen"},
    {Type::Blocks, "Blockierte Aufgaben"},
    {Type::ShouldFollow, "Bevorzugte Vorgänger", "Bevorzugten Vorgänger hinzufügen"},
    {Type::ShouldPrecede, "Bevorzugte Nachfolger"},
    {Type::RelatesTo, "Verwandte Aufgaben", "Verwandte Aufgabe hinzufügen"},
};

class TaskRelationsDialog final : public QDialog {
public:
    TaskRelationsDialog(QWidget *parent, ApiClient &apiClient, const int taskId, const QString &taskName)
        : QDialog(parent), apiClient(apiClient), taskId(taskId) {
        setWindowTitle("Beziehungen verwalten – " + taskName);
        auto *layout = new QVBoxLayout(this);
        tree = new QTreeWidget(this);
        tree->setHeaderHidden(true);
        tree->setAccessibleName("Bestehende Beziehungen");
        layout->addWidget(tree, 1);

        status = new QLabel(this);
        status->setWordWrap(true);
        layout->addWidget(status);

        auto *form = new QFormLayout;
        type = new QComboBox(this);
        for (const RelationGroup &group : groups) {
            if (group.addLabel) {
                type->addItem(QString::fromUtf8(group.addLabel), static_cast<int>(group.type));
            }
        }
        form->addRow("Beziehung", type);
        search = new QLineEdit(this);
        search->setPlaceholderText("Aufgaben suchen");
        form->addRow("Suche", search);
        target = new QComboBox(this);
        target->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        target->setMinimumContentsLength(25);
        target->setPlaceholderText("Aufgaben werden geladen …");
        form->addRow("Aufgabe", target);
        layout->addLayout(form);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
        buttons->button(QDialogButtonBox::Close)->setText("Schließen");
        add = buttons->addButton("Hinzufügen", QDialogButtonBox::ActionRole);
        remove = buttons->addButton("Beziehung entfernen", QDialogButtonBox::ActionRole);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(type, &QComboBox::currentIndexChanged, this, [this] { renderTargets(); });
        connect(search, &QLineEdit::textChanged, this, [this] { renderTargets(); });
        connect(target, &QComboBox::currentIndexChanged, this, [this] { updateActions(); });
        connect(tree, &QTreeWidget::currentItemChanged, this, [this] { updateActions(); });
        connect(add, &QPushButton::clicked, this, [this] { addRelation(); });
        connect(remove, &QPushButton::clicked, this, [this] { removeRelation(); });

        prepareFormDialog(*this, *buttons, 580);
        resize(width(), 650);
        loadRelations();
        apiClient.getTasks(*this, [this](std::optional<std::vector<Task>> received) {
            if (!received) {
                target->setPlaceholderText("Aufgaben konnten nicht geladen werden.");
                return;
            }
            tasks = std::move(*received);
            tasksReady = true;
            for (const Task &task : tasks) {
                ++taskNameCounts[task.name];
            }
            std::ranges::sort(tasks, {}, &Task::name);
            renderTargets();
        });
    }

private:
    Type selectedType() const {
        return static_cast<Type>(type->currentData().toInt());
    }

    void updateActions() {
        const bool canAdd = !busy && relationsReady && tasksReady;
        type->setEnabled(canAdd);
        search->setEnabled(canAdd);
        target->setEnabled(canAdd && target->count() > 0);
        add->setEnabled(canAdd && target->currentIndex() >= 0);
        const auto *item = tree->currentItem();
        remove->setEnabled(!busy && relationsReady && item && item->parent());
    }

    void renderTargets() {
        if (!tasksReady) {
            return;
        }

        const QSignalBlocker blocker(target);
        const auto previous = target->currentData();
        const QString query = search->text().trimmed();
        const Type kind = selectedType();
        target->clear();
        for (const Task &task : tasks) {
            if (task.id == taskId || std::ranges::any_of(relations, [&](const TaskRelation &relation) {
                    return relation.type == kind && relation.relatedTaskId == task.id;
                })) {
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
        target->setCurrentIndex(previous.isValid() ? target->findData(previous) : -1);
        updateActions();
    }

    void loadRelations(const QString &message = {}) {
        busy = true;
        status->setText("Beziehungen werden geladen …");
        status->show();
        updateActions();
        apiClient.getTaskRelations(taskId, *this, [this, message](auto received) {
            busy = false;
            relationsReady = received.has_value();
            if (received) {
                relations = std::move(*received);
                tree->clear();
                for (const RelationGroup &group : groups) {
                    auto *heading = new QTreeWidgetItem(tree, {QString::fromUtf8(group.name)});
                    heading->setFlags(heading->flags() & ~Qt::ItemIsSelectable);
                    for (const TaskRelation &relation : relations) {
                        if (relation.type == group.type) {
                            auto *item = new QTreeWidgetItem(heading, {relation.relatedTaskName});
                            item->setData(0, Qt::UserRole, relation.id);
                        }
                    }
                    heading->setExpanded(true);
                }
                status->setText(message);
                status->setVisible(!message.isEmpty());
                renderTargets();
            } else {
                status->setText("Beziehungen konnten nicht geladen werden.");
            }
            updateActions();
        });
    }

    void addRelation() {
        busy = true;
        updateActions();
        apiClient.createTaskRelation(taskId, target->currentData().toInt(), selectedType(), *this,
            [this](const int code) {
                if (code == 409) {
                    loadRelations("Diese Beziehung besteht bereits.");
                } else {
                    loadRelations(code == 201 ? QString{} : QStringLiteral("Die Beziehung konnte nicht hinzugefügt werden."));
                }
            });
    }

    void removeRelation() {
        const int id = tree->currentItem()->data(0, Qt::UserRole).toInt();
        busy = true;
        updateActions();
        apiClient.deleteTaskRelation(taskId, id, *this, [this](const int code) {
            loadRelations(code == 204 ? QString{} : QStringLiteral("Die Beziehung konnte nicht entfernt werden."));
        });
    }

    ApiClient &apiClient;
    const int taskId;
    QTreeWidget *tree;
    QLabel *status;
    QComboBox *type;
    QLineEdit *search;
    QComboBox *target;
    QPushButton *add;
    QPushButton *remove;
    std::vector<Task> tasks;
    std::vector<TaskRelation> relations;
    QHash<QString, int> taskNameCounts;
    bool busy = false;
    bool tasksReady = false;
    bool relationsReady = false;
};
}

void showTaskRelationsDialog(QWidget *parent, ApiClient &apiClient, const int taskId, const QString &taskName) {
    TaskRelationsDialog dialog(parent, apiClient, taskId, taskName);
    execDialog(dialog);
}
