#include "ViewTemplate.h"

#include "ListUi.h"
#include "Theme.h"

#include <QAction>
#include <QFrame>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QSizePolicy>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

class ToolbarActionsButton final : public QToolButton {
public:
    explicit ToolbarActionsButton(QWidget *parent) : QToolButton(parent) {
        setObjectName("viewTemplateActions");
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setPopupMode(QToolButton::InstantPopup);
    }

    QSize sizeHint() const override {
        ensurePolished();
        const int padding = Theme::metric("spaceMd");
        const int gap = Theme::metric("spaceSm");
        return {2 * padding + fontMetrics().horizontalAdvance(text()) + gap + chevronWidth,
                Theme::metric("formFieldHeight")};
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QStyleOptionToolButton option;
        initStyleOption(&option);
        option.features.setFlag(QStyleOptionToolButton::HasMenu, false);
        option.text.clear();

        QStylePainter painter(this);
        painter.drawComplexControl(QStyle::CC_ToolButton, option);

        const int padding = Theme::metric("spaceMd");
        const int gap = Theme::metric("spaceSm");
        const QRect label = rect().adjusted(padding, 0, -padding - gap - chevronWidth, 0);
        painter.drawItemText(label, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                             option.palette, isEnabled(), text(), QPalette::ButtonText);

        const QPointF center(width() - padding - chevronWidth / 2.0, height() / 2.0);
        const QPointF chevron[]{center + QPointF(-4, -2), center + QPointF(0, 2), center + QPointF(4, -2)};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Theme::color(isEnabled() ? "textSecondary" : "textDisabled"),
                            1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(chevron, 3);
    }

private:
    static constexpr int chevronWidth = 10;
};

}

ViewTemplate::ViewTemplate(const QString &searchLabel, std::initializer_list<ToolbarAction> actions, QWidget *parent)
    : QWidget(parent), viewLayout(new QVBoxLayout(this)) {
    viewLayout->setContentsMargins(0, 0, 0, 0);
    viewLayout->setSpacing(0);

    const auto actionCount = actions.size();
    if (searchLabel.isEmpty() && actionCount == 0) {
        return;
    }

    const int margin = Theme::metric("spaceMd");
    auto *toolbarRow = new QHBoxLayout;
    toolbarRow->setContentsMargins(margin, margin, margin, margin);
    viewLayout->addLayout(toolbarRow);

    auto *toolbar = new QFrame(this);
    toolbar->setObjectName("viewTemplateToolbar");
    toolbar->setStyleSheet(Theme::style(Theme::viewToolbar));
    toolbar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    toolbarRow->addWidget(toolbar);

    auto *toolbarLayout = new QHBoxLayout(toolbar);
    const int horizontal = Theme::metric("spaceMd");
    const int vertical = Theme::metric("spaceSm");
    toolbarLayout->setContentsMargins(horizontal, vertical, horizontal, vertical);
    toolbarLayout->setSpacing(vertical);

    if (actionCount != 0) {
        auto *button = new ToolbarActionsButton(toolbar);
        button->setText(actionCount == 1 ? QStringLiteral("1 Aktion")
                                         : QStringLiteral("%1 Aktionen").arg(actionCount));

        auto *menu = new QMenu(button);
        for (const auto &action : actions) {
            auto *item = menu->addAction(action.icon, action.label);
            connect(item, &QAction::triggered, this, action.run, Qt::QueuedConnection);
        }
        button->setMenu(menu);
        toolbarLayout->addWidget(button);
    }

    if (searchLabel.isEmpty()) {
        toolbarLayout->addStretch(1);
    } else {
        searchField = addSearchField(*toolbarLayout, searchLabel);
        connect(searchField, &QLineEdit::textChanged, this, &ViewTemplate::searchTextChanged);
    }
}

void ViewTemplate::addContentWidget(QWidget *widget) {
    viewLayout->addWidget(widget, 1);
}

QString ViewTemplate::searchText() const {
    return searchField ? searchField->text() : QString{};
}
