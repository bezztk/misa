#include "TaskRelationsDialog.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "TaskLink.h"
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
}

QString taskRelationSentenceTemplate(const TaskRelationType type) {
    const auto *presentation = std::ranges::find(presentations, type, &RelationPresentation::type);
    return presentation == std::end(presentations) ? QString{} : QString::fromUtf8(presentation->sentence);
}

QWidget *createTaskRelationRow(ApiClient &apiClient, const Task &task, const TaskRelationType type, QWidget *parent) {
    const QString sentence = taskRelationSentenceTemplate(type);
    const auto placeholder = sentence.indexOf("%1");
    auto *row = new QWidget(parent);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    const auto addText = [row, layout](const QString &text) {
        if (!text.isEmpty()) {
            layout->addWidget(new QLabel(text, row));
        }
    };
    addText(sentence.left(placeholder).trimmed());
    layout->addWidget(new TaskLink(apiClient, task, row));
    addText(sentence.mid(placeholder + 2).trimmed());
    layout->addStretch();
    return row;
}

namespace {
class TaskRelationsDialog final : public QDialog {
public:
    TaskRelationsDialog(QWidget *parent, ApiClient &apiClient, const int taskId, const QString &taskName)
        : QDialog(parent), apiClient(apiClient), taskId(taskId) {
        setWindowTitle("Beziehungen verwalten – " + taskName);
        bodyLayout = new QVBoxLayout(this);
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
        relationRows->setSpacing(Theme::metric("spaceSm"));
        relationRows->setAlignment(Qt::AlignTop);
        relationArea->setWidget(rows);
        rows->setAutoFillBackground(false);
        relationArea->hide();
        bodyLayout->addWidget(relationArea);

        status = new QLabel(this);
        status->setWordWrap(true);
        auto textFont = status->font();
        textFont.setPixelSize(Theme::metric("fontTitle"));
        status->setFont(textFont);
        bodyLayout->addWidget(status);

        formLayout = new QFormLayout;
        type = new QComboBox(this);
        for (const RelationPresentation &presentation : presentations) {
            if (presentation.addLabel) {
                type->addItem(QString::fromUtf8(presentation.addLabel), static_cast<int>(presentation.type));
            }
        }
        formLayout->addRow("Beziehung", type);
        search = new QLineEdit(this);
        search->setPlaceholderText("Aufgaben suchen");
        formLayout->addRow("Suche", search);
        target = new QComboBox(this);
        target->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        target->setMinimumContentsLength(25);
        target->setPlaceholderText("Aufgaben werden geladen …");
        formLayout->addRow("Aufgabe", target);
        bodyLayout->addLayout(formLayout);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
        buttons->button(QDialogButtonBox::Close)->setText("Schließen");
        add = buttons->addButton("Hinzufügen", QDialogButtonBox::ActionRole);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(type, &QComboBox::currentIndexChanged, this, [this] { renderTargets(); });
        connect(search, &QLineEdit::textChanged, this, [this] { renderTargets(); });
        connect(target, &QComboBox::currentIndexChanged, this, [this] { updateActions(); });
        connect(add, &QPushButton::clicked, this, [this] { addRelation(); });

        prepareFormDialog(*this, *buttons, 580);
        footer = buttons->parentWidget();
        loadRelations();
        connect(&apiClient, &ApiClient::taskReceived, this, [this](const std::vector<Task> &received) {
            setTasks(received);
        });
        apiClient.getTasks(*this, [this](std::optional<std::vector<Task>> received) {
            if (!received) {
                target->setPlaceholderText("Aufgaben konnten nicht geladen werden.");
                return;
            }
            setTasks(std::move(*received));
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
    Type selectedType() const {
        return static_cast<Type>(type->currentData().toInt());
    }

    void updateActions() {
        const bool canAdd = !busy && relationsReady && tasksReady;
        type->setEnabled(canAdd);
        search->setEnabled(canAdd);
        target->setEnabled(canAdd && target->count() > 0);
        add->setEnabled(canAdd && target->currentIndex() >= 0);
        relationArea->setEnabled(!busy && relationsReady);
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

    void setTasks(std::vector<Task> received) {
        tasks = std::move(received);
        tasksReady = true;
        taskNameCounts.clear();
        for (const Task &task : tasks) {
            ++taskNameCounts[task.name];
        }
        std::ranges::sort(tasks, {}, &Task::name);
        renderTargets();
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
            const auto task = std::ranges::find(tasks, relation.relatedTaskId, &Task::id);
            if (task == tasks.end() || taskRelationSentenceTemplate(relation.type).isEmpty()) {
                continue;
            }

            auto *row = new QWidget(relationArea->widget());
            auto *layout = new QHBoxLayout(row);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(Theme::metric("spaceSm"));
            layout->addWidget(createTaskRelationRow(apiClient, *task, relation.type, row), 1);

            auto *remove = new QToolButton(row);
            const QString removeLabel = "Beziehung entfernen – " + task->name;
            remove->setIcon(Icons::get(Icons::Delete));
            remove->setIconSize(Theme::iconSize("iconSmall"));
            remove->setAutoRaise(true);
            remove->setAccessibleName(removeLabel);
            remove->setToolTip(removeLabel);
            connect(remove, &QToolButton::clicked, this, [this, id = relation.id] { removeRelation(id); });
            layout->addWidget(remove, 0, Qt::AlignTop);
            relationRows->addWidget(row);
        }
        relationArea->setVisible(relationRows->count() > 0);
    }

    void fitContents() {
        const QMargins margins = bodyLayout->contentsMargins();
        const int contentWidth = width() - margins.left() - margins.right();
        const int spacing = bodyLayout->spacing();
        const int formHeight = formLayout->hasHeightForWidth()
            ? formLayout->heightForWidth(contentWidth)
            : formLayout->sizeHint().height();
        int bodyHeight = margins.top() + formHeight + margins.bottom();

        if (!relationArea->isHidden()) {
            const int maxHeight = screen()->availableGeometry().height() / 3;
            const int rowsHeight = relationRows->hasHeightForWidth()
                ? relationRows->totalHeightForWidth(contentWidth)
                : relationRows->sizeHint().height();
            const int areaHeight = qMin(rowsHeight, maxHeight);
            relationArea->setFixedHeight(areaHeight);
            bodyHeight += spacing + areaHeight;
        }
        if (!status->isHidden()) {
            bodyHeight += spacing + status->heightForWidth(contentWidth);
        }

        setFixedHeight(bodyHeight + footer->sizeHint().height());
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
                renderTargets();
            } else {
                status->setText("Beziehungen konnten nicht geladen werden.");
            }
            updateActions();
            fitContents();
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

    void removeRelation(const int id) {
        busy = true;
        updateActions();
        apiClient.deleteTaskRelation(taskId, id, *this, [this](const int code) {
            loadRelations(code == 204 ? QString{} : QStringLiteral("Die Beziehung konnte nicht entfernt werden."));
        });
    }

    ApiClient &apiClient;
    const int taskId;
    QVBoxLayout *bodyLayout;
    QFormLayout *formLayout;
    QWidget *footer;
    QScrollArea *relationArea;
    QVBoxLayout *relationRows;
    QLabel *status;
    QComboBox *type;
    QLineEdit *search;
    QComboBox *target;
    QPushButton *add;
    std::vector<Task> tasks;
    std::vector<TaskRelation> relations;
    QHash<QString, int> taskNameCounts;
    bool busy = false;
    bool tasksReady = false;
    bool relationsReady = false;
};
}

void showTaskRelationsDialog(
    QWidget *parent, ApiClient &apiClient, const int taskId, const QString &taskName
) {
    TaskRelationsDialog dialog(parent, apiClient, taskId, taskName);
    execDialog(dialog);
}
