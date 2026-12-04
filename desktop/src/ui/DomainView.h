#ifndef DESKTOP_DOMAINVIEW_H
#define DESKTOP_DOMAINVIEW_H

#include "../api/ApiClient.h"

#include <QWidget>

#include <functional>

class QPoint;
class QModelIndex;
class QLabel;
class QComboBox;
class QPushButton;
class QTimer;
class QToolButton;
class QStandardItem;
class QStandardItemModel;
class QStackedWidget;
class DocumentEditor;
class DocumentStatus;
class EmptyState;
class SaveStatus;
class QListView;
class QTreeView;
class QHBoxLayout;

class DomainView : public QWidget {
public:
    using NodeOpenHandler = std::function<void(int, const QString &)>;
    using BeforeNodeActionHandler = std::function<
        void(int, std::function<void()>)
    >;

    explicit DomainView(ApiClient &apiClient, QWidget *parent = nullptr);
    void saveBeforeClose(std::function<void()> continuation);
    void refreshTasks();
    void setNodeOpenHandler(NodeOpenHandler handler);
    void setTaskOpenHandler(std::function<void(int)> handler);
    void setBeforeNodeActionHandler(BeforeNodeActionHandler handler);
    void showNode(int nodeId, const DomainView *navigation);

private:
    void renderDomainTree(
        const std::vector<MetadataItem> &domains,
        const std::vector<DomainNode> &nodes
    );
    void showDomainTreeContextMenu(const QPoint &position);
    void showDomainNodeContextMenu(const QModelIndex &index, const QPoint &globalPosition);
    void showDomainNodeComments(int nodeId);
    void createTask(int nodeId);
    void editTask(int taskId);
    void showTaskComments(int taskId);
    QStandardItem *findDomainItem(int domainId);
    QStandardItem *findDomainNodeItem(int nodeId);
    void requestDocumentChange(int nodeId, bool hasDocument = false);
    void continueDocumentChange();
    void showDocument(const Document &document, QStandardItem *item);
    void startSave();
    void finishPendingActions();
    void createFlashcard(int nodeId);
    void editFlashcard(int row);
    void showFlashcardComments(int flashcardId);
    void updateFlashcardCount(int nodeId, int count);
    void updateFlashcardView();
    void addSource(int nodeId);
    void renderSources(const std::vector<Source> &sources);
    void updateFlashcardStatus(std::optional<int> statusId);
    void updateDocumentStatus(
        std::optional<int> completenessId,
        std::optional<int> verificationStatusId,
        std::optional<int> verificationLevelId
    );
    void renderTasks();
    void updateCurrentTaskCount();
    void updateDomainCounts();
    void prepareNodeAction(int nodeId, std::function<void()> continuation);

    ApiClient &apiClient;
    QTreeView *treeView;
    QStandardItemModel *model;
    std::vector<DomainNode> domainNodes;
    QWidget *editorWidget;
    QStackedWidget *documentContent;
    EmptyState *emptyDocumentState;
    QWidget *documentMetadataWidget;
    DocumentStatus *documentStatus;
    SaveStatus *saveStatus;
    DocumentEditor *documentEditor;
    QPushButton *editModeButton;
    QToolButton *detailsButton;
    QLabel *flashcardSectionStatusLabel;
    QListView *flashcardListView;
    QStandardItemModel *flashcardModel;
    QListView *sourceListView;
    QStandardItemModel *sourceModel;
    QListView *taskListView;
    QStandardItemModel *taskModel;
    std::vector<Task> currentTasks;
    bool tasksLoaded = false;
    std::vector<Flashcard> currentFlashcards;
    QTimer *autosaveTimer;
    QTimer *maximumAutosaveTimer;
    int currentNodeId = -1;
    int currentDocumentNodeId = -1;
    int pendingDocumentNodeId = -1;
    int creatingDocumentNodeId = -1;
    bool pendingNodeHasDocument = false;
    bool documentChangePending = false;
    bool documentLoadPending = false;
    bool saveInProgress = false;
    bool commentIndicatorPressed = false;
    int savingDocumentNodeId = -1;
    QString savedContent;
    QString savingContent;
    std::function<void()> closeContinuation;
    NodeOpenHandler nodeOpenHandler;
    std::function<void(int)> taskOpenHandler;
    BeforeNodeActionHandler beforeNodeActionHandler;
    int initialNodeId = -1;
    bool nodeOnly = false;
};

#endif // DESKTOP_DOMAINVIEW_H
