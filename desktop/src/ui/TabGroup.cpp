#include "TabGroup.h"
#include "SoundFeedback.h"
#include "resources/Icons.h"
#include "Theme.h"

#include <QColor>
#include <QCursor>
#include <QEvent>
#include <QPointer>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int tabCloseInset = 4;
constexpr int minimumTabWidth = 120;
constexpr int maximumTabWidth = 240;

QString tabLabel(QString title) {
    return title.replace("&", "&&");
}

QString tabTooltip(const QString &title) {
    return "<qt>" + title.toHtmlEscaped() + "</qt>";
}

class TabCloseSlot final : public QWidget {
public:
    explicit TabCloseSlot(QWidget *parent) : QWidget(parent), button(new QToolButton(this)) {
        button->setFixedSize(24, 24);
        button->setIcon(Icons::get(Icons::Close));
        button->setIconSize(Theme::iconSize("iconSmall"));
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setAccessibleName("Tab schließen");
        button->setStyleSheet(Theme::style(Theme::tabCloseButton));
        button->hide();

        setFixedSize(button->width() + tabCloseInset, button->height());
    }

    QToolButton *closeButton() const {
        return button;
    }

private:
    QToolButton *button;
};

class WorkspaceTabBar final : public FeedbackTabBar {
public:
    explicit WorkspaceTabBar(QWidget *parent) : FeedbackTabBar(parent) {
        setAttribute(Qt::WA_Hover);
        setMouseTracking(true);
    }

    void addCloseSlot(const int index, TabCloseSlot *slot) {
        setTabButton(index, RightSide, slot);
        slot->closeButton()->installEventFilter(this);
        updateHoveredCloseButton();
    }

protected:
    QSize tabSizeHint(const int index) const override {
        QSize size = QTabBar::tabSizeHint(index);
        size.setWidth(std::clamp(size.width(), minimumTabWidth, maximumTabWidth));
        return size;
    }

    QSize minimumTabSizeHint(const int index) const override {
        return {minimumTabWidth, tabSizeHint(index).height()};
    }

    bool event(QEvent *event) override {
        const bool handled = FeedbackTabBar::event(event);
        switch (event->type()) {
            case QEvent::Enter:
            case QEvent::Leave:
            case QEvent::HoverEnter:
            case QEvent::HoverMove:
            case QEvent::HoverLeave:
                updateHoveredCloseButton();
                break;
            default:
                break;
        }
        return handled;
    }

    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Enter || event->type() == QEvent::Leave) {
            updateHoveredCloseButton();
        }
        return QTabBar::eventFilter(watched, event);
    }

    void tabLayoutChange() override {
        QTabBar::tabLayoutChange();
        updateHoveredCloseButton();
    }

private:
    void updateHoveredCloseButton() {
        const QPoint position = mapFromGlobal(QCursor::pos());
        const int index = underMouse() ? tabAt(position) : -1;
        QToolButton *next = nullptr;
        if (index >= 0) {
            auto *slot = static_cast<TabCloseSlot *>(tabButton(index, RightSide));
            const auto *child = childAt(position);
            if (slot && (!child || child == slot || child == slot->closeButton())) {
                next = slot->closeButton();
            }
        }
        if (next == hoveredCloseButton.data()) {
            return;
        }
        auto *previous = hoveredCloseButton.data();
        hoveredCloseButton = next;
        if (previous) {
            previous->hide();
        }
        if (next) {
            next->show();
        }
    }

    QPointer<QToolButton> hoveredCloseButton;
};

class WorkspaceTabWidget final : public QTabWidget {
public:
    explicit WorkspaceTabWidget(QWidget *parent = nullptr) : QTabWidget(parent) {
        setTabBar(new WorkspaceTabBar(this));
    }

protected:
    void keyPressEvent(QKeyEvent *event) override {
        const auto *previous = currentWidget();
        QTabWidget::keyPressEvent(event);
        if (currentWidget() && previous != currentWidget()) {
            SoundFeedback::instance().play(SoundFeedback::Cue::TabChanged);
        }
    }
};

} // namespace

TabGroup::TabGroup(QWidget *parent) : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    tabs = new WorkspaceTabWidget(this);
    tabs->setObjectName("workspaceTabs");
    tabs->setDocumentMode(true);
    tabs->setMovable(true);
    tabs->setElideMode(Qt::ElideRight);
    tabs->setUsesScrollButtons(true);
    tabs->setIconSize(Theme::iconSize("iconStandard"));
    auto *bar = tabs->tabBar();
    bar->setObjectName("workspaceTabBar");
    bar->setExpanding(false);
    tabs->setStyleSheet(Theme::style(Theme::workspaceTabs));
    bar->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(tabs);

    connect(tabs, &QTabWidget::currentChanged, this, [this](const int index) {
        if (index >= 0) {
            emit focusRequested(this);
        }
    });
    connect(
        tabs->tabBar(),
        &QWidget::customContextMenuRequested,
        this,
        [this](const QPoint &position) {
            const int index = tabs->tabBar()->tabAt(position);
            if (index < 0) {
                return;
            }
            emit tabContextMenuRequested(
                this,
                tabs->widget(index),
                tabs->tabBar()->mapToGlobal(position)
            );
        }
    );
}

void TabGroup::addView(QWidget *view, const QString &title, const QIcon &icon) {
    view->setAutoFillBackground(true);

    const int index = tabs->addTab(view, icon, tabLabel(title));
    tabs->setTabToolTip(index, tabTooltip(title));
    auto *bar = static_cast<WorkspaceTabBar *>(tabs->tabBar());
    auto *closeSlot = new TabCloseSlot(bar);
    bar->addCloseSlot(index, closeSlot);
    connect(closeSlot->closeButton(), &QToolButton::clicked, this, [this, view] {
        emit tabCloseRequested(this, view);
    });
    tabs->setCurrentWidget(view);
    emit focusRequested(this);
}

void TabGroup::removeView(QWidget *view) {
    const int index = tabs->indexOf(view);
    if (index >= 0) {
        tabs->removeTab(index);
    }
}

void TabGroup::setCurrentView(QWidget *view) {
    tabs->setCurrentWidget(view);
    view->setFocus(Qt::OtherFocusReason);
    emit focusRequested(this);
}

void TabGroup::setViewTitle(QWidget *view, const QString &title) {
    const int index = tabs->indexOf(view);
    if (index >= 0) {
        tabs->setTabText(index, tabLabel(title));
        tabs->setTabToolTip(index, tabTooltip(title));
    }
}

QWidget *TabGroup::currentView() const {
    return tabs->currentWidget();
}

bool TabGroup::isEmpty() const {
    return tabs->count() == 0;
}
