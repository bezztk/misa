#include "IdeaView.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "CommentUi.h"
#include "DialogUtils.h"
#include "GoalSelection.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QStyleOption>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace {

class ElidedLabel final : public QLabel {
public:
    ElidedLabel(const QString &text, QWidget *parent)
        : QLabel(parent), fullText(text.simplified()) {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setText(fullText);
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QLabel::resizeEvent(event);
        setText(fontMetrics().elidedText(fullText, Qt::ElideRight, contentsRect().width()));
    }

private:
    QString fullText;
};

class IdeaRow final : public QAbstractButton {
public:
    explicit IdeaRow(QWidget *parent) : QAbstractButton(parent) {
        setObjectName("ideaRow");
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QStyleOption option;
        option.initFrom(this);
        QPainter painter(this);
        style()->drawPrimitive(QStyle::PE_Widget, &option, &painter, this);
    }
};

} // namespace

IdeaView::IdeaView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client), scroll(new QScrollArea(this)) {
    auto *outerLayout = new QHBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    outerLayout->addWidget(scroll);

    auto *phaseContent = new QWidget;
    phaseContent->setStyleSheet(Theme::style(Theme::ideaPhases));
    phaseLayout = new QVBoxLayout(phaseContent);
    phaseLayout->setContentsMargins(0, 0, 0, Theme::metric("spaceXl"));
    phaseLayout->setSpacing(Theme::metric("spaceLg"));
    phaseLayout->setAlignment(Qt::AlignTop);
    scroll->setWidget(phaseContent);
    phaseContent->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    connect(&apiClient, &ApiClient::ideasReceived, this,
            [this](const std::vector<Idea> &receivedIdeas) {
                ideas = receivedIdeas;
                renderIdeas();
            });
    connect(&apiClient, &ApiClient::contextsReceived, this,
            [this](const std::vector<Context> &receivedContexts) {
                contexts = receivedContexts;
                renderIdeas();
            });
    connect(&apiClient, &ApiClient::commentCreated, this,
            [this](const int entityId, const Comment &comment) {
                if (Idea *idea = ideaById(entityId)) {
                    idea->comments.push_back(comment);
                    renderIdeas();
                }
            });
    connect(&apiClient, &ApiClient::commentUpdated, this, [this](const Comment &comment) {
        if (Idea *idea = ideaById(comment.entityId)) {
            const auto existing = std::ranges::find(idea->comments, comment.id, &Comment::id);
            if (existing != idea->comments.end()) {
                *existing = comment;
            }
        }
    });
    connect(&apiClient, &ApiClient::commentDeleted, this, [this](const int id) {
        for (Idea &idea : ideas) {
            if (std::erase_if(idea.comments, [id](const Comment &comment) { return comment.id == id; })) {
                renderIdeas();
                break;
            }
        }
    });
    apiClient.getContexts();
}

void IdeaView::refreshMetadata() {
    renderIdeas();
}

void IdeaView::showIdea(const int id) {
    linkedIdeaId = id;
    revealLinkedIdea = true;
    renderIdeas();
}

void IdeaView::renderIdeas() {
    if (const auto *focused = focusWidget(); focused && focused->hasFocus()) {
        revealLinkedIdea |= focused->property("linkedIdea").toBool();
    }
    while (QLayoutItem *item = phaseLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    constexpr std::array phaseIcons{
        std::pair{1, Icons::Inbox},
        std::pair{2, Icons::Sprout},
        std::pair{3, Icons::Blueprint},
        std::pair{5, Icons::Search},
    };
    const auto &phases = apiClient.metadata().ideaPhases;
    QWidget *rowToReveal = nullptr;
    for (const auto &[phaseId, icon] : phaseIcons) {
        const auto phase = std::ranges::find(phases, phaseId, &MetadataItem::id);
        if (phase == phases.end()) {
            continue;
        }
        auto *section = new QWidget;
        auto *sectionLayout = new QVBoxLayout(section);
        sectionLayout->setContentsMargins(0, 0, 0, 0);
        sectionLayout->setSpacing(0);

        auto *header = new QFrame(section);
        header->setObjectName("ideaPhaseHeader");
        header->setProperty("phaseId", phaseId);
        auto *heading = new QHBoxLayout(header);
        const int horizontalInset = Theme::metric("spaceLg");
        const int verticalInset = Theme::metric("spaceMd");
        heading->setContentsMargins(horizontalInset, verticalInset, horizontalInset, verticalInset);
        heading->setSpacing(Theme::metric("spaceSm"));
        auto *phaseIcon = new QLabel(header);
        phaseIcon->setPixmap(Icons::get(icon, Theme::color("textSecondary")).pixmap(Theme::iconSize("iconNavigation")));
        heading->addWidget(phaseIcon, 0, Qt::AlignVCenter);
        auto *name = new QLabel(phase->name, header);
        name->setObjectName("ideaPhaseName");
        heading->addWidget(name, 1);
        sectionLayout->addWidget(header);

        for (const Idea &idea : ideas) {
            const bool linked = linkedIdeaId == idea.id;
            if (idea.phaseId != phaseId || (idea.stateId != 1 && !linked)) {
                continue;
            }
            if (sectionLayout->count() > 1) {
                auto *separator = new QFrame(section);
                separator->setObjectName("ideaSeparator");
                separator->setFixedHeight(Theme::metric("borderWidth"));
                sectionLayout->addWidget(separator);
            }
            auto *row = createRow(idea, section);
            sectionLayout->addWidget(row);
            if (linked) {
                row->setProperty("linkedIdea", true);
                if (revealLinkedIdea) {
                    rowToReveal = row;
                }
            }
        }
        if (sectionLayout->count() == 1) {
            auto *empty = new QLabel(QString("Kein Gedanke in %1").arg(phase->name), section);
            empty->setObjectName("ideaPhaseEmpty");
            empty->setContentsMargins(horizontalInset, verticalInset, horizontalInset, verticalInset);
            sectionLayout->addWidget(empty);
        }
        phaseLayout->addWidget(section);
    }
    if (rowToReveal) {
        QMetaObject::invokeMethod(rowToReveal, [this, rowToReveal] {
            phaseLayout->activate();
            scroll->ensureWidgetVisible(rowToReveal);
            rowToReveal->setFocus(Qt::OtherFocusReason);
            revealLinkedIdea = false;
        }, Qt::QueuedConnection);
    }
}

QWidget *IdeaView::createRow(const Idea &idea, QWidget *parent) {
    auto *ideaRow = new IdeaRow(parent);
    ideaRow->setAccessibleName("Idee bearbeiten: " + idea.title);
    auto *row = new QGridLayout(ideaRow);
    const int horizontalInset = Theme::metric("spaceLg");
    const int verticalInset = Theme::metric("spaceMd");
    row->setContentsMargins(horizontalInset, verticalInset, horizontalInset, verticalInset);
    row->setHorizontalSpacing(Theme::metric("spaceSm"));
    row->setVerticalSpacing(Theme::metric("spaceXs"));
    row->setColumnStretch(0, 1);

    auto *title = new ElidedLabel(idea.title, ideaRow);
    auto titleFont = title->font();
    titleFont.setPixelSize(Theme::metric("fontTitle"));
    titleFont.setWeight(Theme::fontWeight("fontWeightNormal"));
    title->setFont(titleFont);
    row->addWidget(title, 0, 0);

    auto *metadata = new QHBoxLayout;
    metadata->setSpacing(Theme::metric("spaceSm"));
    row->addLayout(metadata, 0, 1, Qt::AlignRight);
    if (!idea.comments.empty()) {
        auto *comments = new QHBoxLayout;
        comments->setSpacing(Theme::metric("spaceTight"));
        auto *icon = new QLabel(ideaRow);
        icon->setPixmap(Icons::get(Icons::Comments).pixmap(Theme::iconSize("iconSmall")));
        comments->addWidget(icon, 0, Qt::AlignVCenter);
        auto *count = new QLabel(QString::number(idea.comments.size()), ideaRow);
        count->setObjectName("ideaCommentCount");
        count->setAccessibleName(QString("%1 Kommentare").arg(idea.comments.size()));
        comments->addWidget(count, 0, Qt::AlignVCenter);
        metadata->addLayout(comments);
    }

    const QString createdAt = germanUiLocale().toString(idea.createdAt.toLocalTime().date(), "dddd, d. MMMM");
    if (!createdAt.isEmpty()) {
        if (!idea.comments.empty()) {
            auto *separator = new QLabel(QStringLiteral("·"), ideaRow);
            separator->setObjectName("ideaMetadataSeparator");
            metadata->addWidget(separator);
        }
        auto *date = new QLabel(createdAt, ideaRow);
        date->setObjectName("ideaDate");
        metadata->addWidget(date);
    }

    const auto context = std::ranges::find(contexts, idea.contextId.value_or(0), &Context::id);
    if (context != contexts.end() && !context->title.trimmed().isEmpty()) {
        auto *assignment = new QLabel(ideaRow);
        assignment->setObjectName("ideaContext");
        assignment->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        assignment->setTextFormat(Qt::RichText);
        assignment->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
        assignment->setContextMenuPolicy(Qt::NoContextMenu);
        assignment->setText(QStringLiteral(
            "Dem Kontext <a href=\"context\" style=\"color: %1;\">%2</a> zugewiesen"
        ).arg(Theme::value("accent"), context->title.toHtmlEscaped()));
        connect(assignment, &QLabel::linkActivated, this, [this, id = context->id] {
            emit openContextRequested(id);
        });
        row->addWidget(assignment, 1, 0, 1, 2);
    }

    auto *menu = new QMenu(ideaRow);
    auto *edit = menu->addAction(Icons::get(Icons::Edit), "Bearbeiten");
    auto *comments = menu->addAction(Icons::get(Icons::Comments), "Kommentare anzeigen");
    menu->addSeparator();
    auto *remove = menu->addAction(Icons::get(Icons::Delete), "Löschen");
    connect(ideaRow, &QAbstractButton::clicked, edit, &QAction::trigger);
    connect(edit, &QAction::triggered, this, [this, id = idea.id] { openEditDialog(id); },
            Qt::QueuedConnection);
    connect(comments, &QAction::triggered, this, [this, id = idea.id] { openComments(id); },
            Qt::QueuedConnection);
    connect(remove, &QAction::triggered, this, [this, id = idea.id] { apiClient.deleteIdea(id); });

    ideaRow->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ideaRow, &QWidget::customContextMenuRequested, menu, [ideaRow, menu](const QPoint &position) {
        menu->popup(ideaRow->mapToGlobal(position));
    });
    return ideaRow;
}

Idea *IdeaView::ideaById(const int id) {
    const auto idea = std::ranges::find(ideas, id, &Idea::id);
    return idea == ideas.end() ? nullptr : &*idea;
}

void IdeaView::openComments(const int id) {
    if (const Idea *idea = ideaById(id)) {
        auto comments = idea->comments;
        showCommentsDialog(this, apiClient, id, "Kommentare – " + idea->title, comments);
    }
}

void IdeaView::openCreateDialog() {
    QDialog dialog(this);
    dialog.setWindowTitle("Idee erstellen");
    auto *layout = new QFormLayout(&dialog);
    auto *titleEdit = new QLineEdit(&dialog);
    auto *contentEdit = new QPlainTextEdit(&dialog);
    contentEdit->setMinimumHeight(180);
    layout->addRow("Titel", titleEdit);
    layout->addRow("Beschreibung", contentEdit);
    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog
    );
    buttons->button(QDialogButtonBox::Save)->setText("Erstellen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons, 600);

    if (execDialog(dialog) != QDialog::Accepted
        || titleEdit->text().trimmed().isEmpty()) {
        return;
    }
    apiClient.createIdea({
        .title = titleEdit->text().trimmed(),
        .content = contentEdit->toPlainText()
    });
}

void IdeaView::openEditDialog(const int id) {
    const Idea *current = ideaById(id);
    if (!current) {
        return;
    }
    const Idea idea = *current;
    QDialog dialog(this);
    dialog.setWindowTitle("Idee bearbeiten");
    auto *layout = new QFormLayout(&dialog);
    auto *titleEdit = new QLineEdit(idea.title, &dialog);
    auto *contentEdit = new QPlainTextEdit(idea.content, &dialog);
    contentEdit->setMinimumHeight(180);
    layout->addRow("Titel", titleEdit);
    layout->addRow("Beschreibung", contentEdit);

    auto *phaseEdit = new QComboBox(&dialog);
    for (const MetadataItem &phase : apiClient.metadata().ideaPhases) {
        phaseEdit->addItem(phase.name, phase.id);
    }
    phaseEdit->setCurrentIndex(phaseEdit->findData(idea.phaseId));
    layout->addRow("Phase", phaseEdit);

    auto *contextEdit = new QComboBox(&dialog);
    contextEdit->addItem("Ohne Kontext", 0);
    for (const Context &context : contexts) {
        contextEdit->addItem(context.title, context.id);
    }
    contextEdit->setCurrentIndex(contextEdit->findData(idea.contextId.value_or(0)));
    layout->addRow("Kontext", contextEdit);
    auto *goalSelection = new GoalSelection(apiClient, *layout, *contextEdit, idea.id);

    auto *stateEdit = new QComboBox(&dialog);
    for (const MetadataItem &state : apiClient.metadata().ideaStates) {
        stateEdit->addItem(state.displayName.value_or(state.name), state.id);
    }
    stateEdit->setCurrentIndex(stateEdit->findData(idea.stateId));
    layout->addRow("Status", stateEdit);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Fertig");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    prepareFormDialog(dialog, *buttons, 600);
    if (execDialog(dialog, true) != QDialog::Accepted) {
        return;
    }

    const QString title = titleEdit->text().trimmed();
    if (!title.isEmpty() && title != idea.title) {
        apiClient.updateIdeaField(id, IdeaField::Title, title);
    }
    const QString content = contentEdit->toPlainText();
    if (content != idea.content) {
        apiClient.updateIdeaField(id, IdeaField::Content, content);
    }
    const int phaseId = phaseEdit->currentData().toInt();
    if (phaseId != idea.phaseId) {
        apiClient.updateIdeaField(id, IdeaField::PhaseId, phaseId);
    }
    const int stateId = stateEdit->currentData().toInt();
    if (stateId != idea.stateId) {
        apiClient.updateIdeaField(id, IdeaField::StateId, stateId);
    }
    const int contextId = contextEdit->currentData().toInt();
    if ((contextEdit->currentIndex() >= 0 && contextId != idea.contextId.value_or(0)) || goalSelection->hasChanged()) {
        apiClient.updateIdeaContext(id, contextId == 0 ? std::nullopt : std::optional(contextId),
                                    goalSelection->goalId());
    }
}
