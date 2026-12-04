#include "IdeaView.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "UiLocale.h"

#include "CommentUi.h"
#include "DialogUtils.h"
#include "IdeaEditDialog.h"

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
    if (const auto *idea = ideaById(id)) {
        showIdeaEditDialog(this, apiClient, *idea);
    }
}
