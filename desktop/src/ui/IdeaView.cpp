#include "IdeaView.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "CommentUi.h"
#include "ContextLink.h"
#include "DialogUtils.h"
#include "IdeaEditDialog.h"
#include "ListUi.h"

#include <QAbstractButton>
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
#include <QScrollArea>
#include <QStyleOption>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace {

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
    phaseLayout->setSpacing(Theme::metric("spaceMd"));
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

    constexpr std::array phaseDescriptions{
        std::pair{1, "Müssen noch vollständig erfasst werden"},
        std::pair{2, "Benötigen Zeit und weitere Überlegungen"},
        std::pair{3, "Müssen konkretisiert und ausgearbeitet werden"},
        std::pair{5, "Müssen abschließend bewertet werden"},
    };
    const auto &phases = apiClient.metadata().ideaPhases;
    QWidget *rowToReveal = nullptr;
    for (const auto &[phaseId, description] : phaseDescriptions) {
        if (std::ranges::find(phases, phaseId, &MetadataItem::id) == phases.end()) {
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
        auto *label = new QLabel(QString::fromUtf8(description), header);
        label->setObjectName("ideaPhaseDescription");
        label->setWordWrap(true);
        heading->addWidget(label, 1);
        auto *count = new QLabel(header);
        count->setObjectName("ideaPhaseCount");
        heading->addWidget(count, 0, Qt::AlignRight | Qt::AlignVCenter);
        sectionLayout->addWidget(header);

        int ideaCount = 0;
        for (const Idea &idea : ideas) {
            const bool linked = linkedIdeaId == idea.id;
            if (idea.phaseId != phaseId || (idea.stateId != 1 && !linked)) {
                continue;
            }
            if (ideaCount > 0) {
                auto *separator = new QFrame(section);
                separator->setObjectName("ideaSeparator");
                separator->setFixedHeight(Theme::metric("borderWidth"));
                sectionLayout->addWidget(separator);
            }
            auto *row = createRow(idea, section);
            sectionLayout->addWidget(row);
            ++ideaCount;
            if (linked) {
                row->setProperty("linkedIdea", true);
                if (revealLinkedIdea) {
                    rowToReveal = row;
                }
            }
        }
        count->setText(QString::number(ideaCount));
        count->setAccessibleName(ideaCount == 1 ? "1 Gedanke" : QString("%1 Gedanken").arg(ideaCount));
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
    const int verticalInset = Theme::metric("spaceSm");
    row->setContentsMargins(horizontalInset, verticalInset, horizontalInset, verticalInset);
    row->setHorizontalSpacing(Theme::metric("spaceSm"));
    row->setVerticalSpacing(Theme::metric("spaceXs"));
    row->setColumnStretch(0, 1);

    auto *title = new ElidedLabel(idea.title, ideaRow);
    title->setObjectName("ideaTitle");
    auto titleFont = title->font();
    titleFont.setPixelSize(Theme::metric("fontTitle"));
    titleFont.setWeight(Theme::fontWeight("fontWeightNormal"));
    title->setFont(titleFont);
    row->addWidget(title, 0, 0, 1, 2);

    int metadataRow = 1;
    const QString content = idea.content.trimmed();
    if (!content.isEmpty()) {
        auto *description = new QLabel(content, ideaRow);
        description->setObjectName("ideaDescription");
        description->setTextFormat(Qt::PlainText);
        description->setTextInteractionFlags(Qt::NoTextInteraction);
        description->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        description->setWordWrap(true);
        row->addWidget(description, metadataRow++, 0, 1, 2);
    }

    const auto context = std::ranges::find(contexts, idea.contextId.value_or(0), &Context::id);
    if (context != contexts.end() && !context->title.trimmed().isEmpty()) {
        auto *link = new ContextLink(apiClient, *context, ideaRow);
        auto linkFont = link->font();
        linkFont.setPixelSize(Theme::metric("fontCaption"));
        link->setFont(linkFont);
        row->addWidget(link, metadataRow, 0, Qt::AlignLeft | Qt::AlignVCenter);
    }

    auto *metadata = new QHBoxLayout;
    metadata->setSpacing(Theme::metric("spaceSm"));
    row->addLayout(metadata, metadataRow, 1, Qt::AlignRight | Qt::AlignVCenter);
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
    if (const auto *idea = ideaById(id)) {
        showIdeaEditDialog(this, apiClient, *idea);
    }
}
