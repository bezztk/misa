#include "TaskRelationsDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>

namespace {
using Type = TaskRelationType;

struct RelationPresentation {
    Type type;
    const char *sentence;
    const char *addLabel = nullptr;
};

constexpr RelationPresentation presentations[]{
    {Type::PartOf, "Ist Teil von %1", "Übergeordnete Aufgabe auswählen"},
    {Type::Contains, "Enthält %1"},
    {Type::DependsOn, "Wird von %1 blockiert", "Abhängigkeit hinzufügen"},
    {Type::Blocks, "Blockiert %1"},
    {Type::ShouldFollow, "Sollte nach %1 ausgeführt werden", "Bevorzugten Vorgänger hinzufügen"},
    {Type::ShouldPrecede, "Sollte vor %1 ausgeführt werden"},
    {Type::RelatesTo, "Steht in Beziehung zu %1", "Verwandte Aufgabe hinzufügen"},
};

class TaskRelationsDialog final : public QDialog {
public:
    TaskRelationsDialog(QWidget *parent, ApiClient &apiClient, const int taskId, const QString &taskName)
        : QDialog(parent), apiClient(apiClient), taskId(taskId) {
        setWindowTitle("Beziehungen verwalten – " + taskName);
        auto *layout = new QVBoxLayout(this);
        list = new QListWidget(this);
        list->setAccessibleName("Bestehende Beziehungen");
        list->hide();
        layout->addWidget(list, 1);

        status = new QLabel(this);
        status->setWordWrap(true);
        layout->addWidget(status);

        auto *form = new QFormLayout;
        type = new QComboBox(this);
        for (const RelationPresentation &presentation : presentations) {
            if (presentation.addLabel) {
                type->addItem(QString::fromUtf8(presentation.addLabel), static_cast<int>(presentation.type));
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
        connect(list, &QListWidget::currentItemChanged, this, [this] { updateActions(); });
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

    std::optional<int> linkedTask() const {
        return linkedTaskId;
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::FocusIn) {
            const auto *label = qobject_cast<QLabel *>(watched);
            if (label && label->parentWidget() == list->viewport()) {
                list->setCurrentIndex(list->indexAt(label->pos()));
            }
        }
        return QDialog::eventFilter(watched, event);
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
        remove->setEnabled(!busy && relationsReady && list->currentItem());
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

    void renderRelations() {
        list->clear();
        for (const TaskRelation &relation : relations) {
            const auto *presentation = std::ranges::find(presentations, relation.type, &RelationPresentation::type);
            if (presentation == std::end(presentations)) {
                continue;
            }

            const QString sentence = QString::fromUtf8(presentation->sentence);
            const QString link = QStringLiteral("<a href=\"task\"><b>%1</b></a>")
                .arg(relation.relatedTaskName.toHtmlEscaped());
            auto *label = new QLabel(sentence.arg(link), list->viewport());
            label->setTextFormat(Qt::RichText);
            label->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
            label->setMargin(Theme::metric("spaceSm"));
            label->installEventFilter(this);
            connect(label, &QLabel::linkActivated, this, [this, id = relation.relatedTaskId] {
                linkedTaskId = id;
                accept();
            });

            auto *item = new QListWidgetItem(list);
            item->setData(Qt::UserRole, relation.id);
            item->setData(Qt::AccessibleTextRole, sentence.arg(relation.relatedTaskName));
            item->setSizeHint(label->sizeHint());
            list->setItemWidget(item, label);
        }
        list->setVisible(list->count() > 0);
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
                renderRelations();
                status->setText(message.isEmpty() && list->count() == 0
                    ? QStringLiteral("Keine Beziehungen vorhanden") : message);
                status->setVisible(!status->text().isEmpty());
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
        const int id = list->currentItem()->data(Qt::UserRole).toInt();
        busy = true;
        updateActions();
        apiClient.deleteTaskRelation(taskId, id, *this, [this](const int code) {
            loadRelations(code == 204 ? QString{} : QStringLiteral("Die Beziehung konnte nicht entfernt werden."));
        });
    }

    ApiClient &apiClient;
    const int taskId;
    QListWidget *list;
    QLabel *status;
    QComboBox *type;
    QLineEdit *search;
    QComboBox *target;
    QPushButton *add;
    QPushButton *remove;
    std::vector<Task> tasks;
    std::vector<TaskRelation> relations;
    QHash<QString, int> taskNameCounts;
    std::optional<int> linkedTaskId;
    bool busy = false;
    bool tasksReady = false;
    bool relationsReady = false;
};
}

std::optional<int> showTaskRelationsDialog(
    QWidget *parent, ApiClient &apiClient, const int taskId, const QString &taskName
) {
    TaskRelationsDialog dialog(parent, apiClient, taskId, taskName);
    execDialog(dialog);
    return dialog.linkedTask();
}
