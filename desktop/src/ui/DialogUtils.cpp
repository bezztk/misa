#include "DialogUtils.h"
#include "SoundFeedback.h"
#include "resources/Icons.h"
#include "Theme.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QEventLoop>
#include <QFileDialog>
#include <QFormLayout>
#include <QHash>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QSizePolicy>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QWindow>

namespace {
constexpr auto customBackdropProperty = "customDialogBackdrop";
constexpr auto dialogFrameProperty = "misaDialogFrame";
QDialog *dialogClosingOnOutsideClick = nullptr;

class DialogTitleBar final : public QWidget {
public:
    DialogTitleBar(QDialog &dialog, QWidget *parent) : QWidget(parent), icon(new QLabel(this)) {
        setObjectName("dialogTitleBar");
        setAttribute(Qt::WA_StyledBackground);
        setFixedHeight(Theme::metric("dialogTitleBarHeight"));

        auto *layout = new QHBoxLayout(this);
        const int rightInset = Theme::metric("spaceSm");
        layout->setContentsMargins(Theme::metric("spaceXl"), 0, rightInset, Theme::metric("borderWidth"));
        layout->setSpacing(Theme::metric("spaceSm"));

        icon->setAttribute(Qt::WA_TransparentForMouseEvents);
        icon->setFixedSize(Theme::iconSize("iconStandard"));
        layout->addWidget(icon);
        updateIcon(dialog);
        dialog.installEventFilter(this);

        auto *title = new QLabel(dialog.windowTitle(), this);
        title->setObjectName("dialogTitle");
        title->setTextFormat(Qt::PlainText);
        title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        title->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(title, 1);
        connect(&dialog, &QWidget::windowTitleChanged, title, &QLabel::setText);

        auto *close = new QToolButton(this);
        close->setObjectName("dialogCloseButton");
        const int buttonSize = Theme::metric("dialogCloseButtonSize");
        close->setFixedSize(buttonSize, buttonSize);
        close->setIcon(Icons::get(Icons::Close, Theme::color("textSecondary")));
        close->setIconSize(Theme::iconSize("iconSmall"));
        close->setAccessibleName("Schließen");
        close->setToolTip("Schließen");
        close->setFocusPolicy(Qt::TabFocus);
        layout->addWidget(close);
        connect(close, &QToolButton::clicked, &dialog, &QWidget::close);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::WindowIconChange || event->type() == QEvent::DevicePixelRatioChange) {
            updateIcon(*static_cast<QDialog *>(watched));
        }
        return QWidget::eventFilter(watched, event);
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && window()->windowHandle()->startSystemMove()) {
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

private:
    void updateIcon(const QDialog &dialog) {
        const bool hasIcon = dialog.testAttribute(Qt::WA_SetWindowIcon);
        if (hasIcon) {
            icon->setPixmap(dialog.windowIcon().pixmap(icon->size(), dialog.devicePixelRatioF()));
        }
        icon->setVisible(hasIcon);
    }

    QLabel *icon;
};

class DialogFrame final : public QWidget {
public:
    explicit DialogFrame(QDialog &dialog)
        : QWidget(&dialog), panel(new QWidget(this)), shadowInset(Theme::metric("dialogShadowInset")) {
        setMouseTracking(true);
        panel->setObjectName("dialogPanel");
        panel->setAttribute(Qt::WA_StyledBackground);
        panel->setCursor(Qt::ArrowCursor);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(shadowInset, shadowInset, shadowInset, shadowInset);
        layout->addWidget(panel);
    }

    QWidget *surface() const { return panel; }
    int shadowWidth() const { return 2 * shadowInset; }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        const QRectF shadow = panel->geometry().translated(0, Theme::metric("borderWidth"));
        const int radius = Theme::metric("radiusSm");
        for (int spread = shadowInset; spread > 0; --spread) {
            painter.setBrush(QColor(0, 0, 0, 4 + shadowInset - spread));
            painter.drawRoundedRect(shadow.adjusted(-spread, -spread, spread, spread),
                                    radius + spread, radius + spread);
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        const auto edges = resizeEdges(event->position().toPoint());
        const bool horizontal = edges.testAnyFlags(Qt::LeftEdge | Qt::RightEdge);
        const bool vertical = edges.testAnyFlags(Qt::TopEdge | Qt::BottomEdge);
        if (horizontal && vertical) {
            const bool forward = edges == (Qt::TopEdge | Qt::RightEdge)
                || edges == (Qt::BottomEdge | Qt::LeftEdge);
            setCursor(forward ? Qt::SizeBDiagCursor : Qt::SizeFDiagCursor);
        } else if (horizontal) {
            setCursor(Qt::SizeHorCursor);
        } else if (vertical) {
            setCursor(Qt::SizeVerCursor);
        } else {
            unsetCursor();
        }
    }

    void mousePressEvent(QMouseEvent *event) override {
        const auto edges = resizeEdges(event->position().toPoint());
        if (event->button() == Qt::LeftButton && edges && window()->windowHandle()->startSystemResize(edges)) {
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

private:
    Qt::Edges resizeEdges(const QPoint &position) const {
        // Extend corner hit areas along the edges of the panel.
        const QRect inner = panel->geometry().adjusted(shadowInset, shadowInset, -shadowInset, -shadowInset);
        Qt::Edges edges;
        if (window()->minimumWidth() < window()->maximumWidth()) {
            if (position.x() < inner.left()) edges |= Qt::LeftEdge;
            if (position.x() > inner.right()) edges |= Qt::RightEdge;
        }
        if (window()->minimumHeight() < window()->maximumHeight()) {
            if (position.y() < inner.top()) edges |= Qt::TopEdge;
            if (position.y() > inner.bottom()) edges |= Qt::BottomEdge;
        }
        return edges;
    }

    QWidget *panel;
    int shadowInset;
};

class DialogBackdrop final : public QWidget {
    Q_OBJECT

public:
    static DialogBackdrop *findIn(const QWidget &window) {
        return window.findChild<DialogBackdrop *>(Qt::FindDirectChildrenOnly);
    }

    static DialogBackdrop *acquire(QWidget *parent, const bool lighter = false) {
        if (!parent) {
            return nullptr;
        }

        QWidget *window = parent->window();
        if (auto *backdrop = findIn(*window)) {
            ++backdrop->dialogCount;
            if (!lighter) {
                ++backdrop->strongCount;
                backdrop->update();
            }
            return backdrop;
        }

        auto *backdrop = new DialogBackdrop(window, lighter);
        backdrop->fitWindow();
        backdrop->show();
        return backdrop;
    }

    void fitWindow() {
        const auto *window = parentWidget();
        const int inset = window->property(dialogFrameProperty).toBool() ? Theme::metric("dialogShadowInset") : 0;
        setGeometry(window->rect().adjusted(inset, inset, -inset, -inset));
    }

    void release(const bool lighter = false) {
        if (--dialogCount == 0) {
            delete this;
        } else if (!lighter) {
            --strongCount;
            update();
        }
    }

protected:
    bool event(QEvent *event) override {
        // The application filter handles outside clicks before they reach the backdrop.
        switch (event->type()) {
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonRelease:
            case QEvent::MouseButtonDblClick:
            case QEvent::MouseMove:
            case QEvent::HoverEnter:
            case QEvent::HoverMove:
            case QEvent::HoverLeave:
            case QEvent::Wheel:
            case QEvent::ContextMenu:
            case QEvent::ToolTip:
                event->accept();
                return true;
            default:
                return QWidget::event(event);
        }
    }

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), Theme::color(strongCount > 0 ? "dialogBackdrop" : "dialogFrameBackdrop"));
    }

private:
    DialogBackdrop(QWidget *window, const bool lighter) : QWidget(window), strongCount(lighter ? 0 : 1) {
        setAttribute(Qt::WA_NoMousePropagation);
        setCursor(Qt::ArrowCursor);
        setFocusPolicy(Qt::NoFocus);
    }

    int dialogCount = 1;
    int strongCount;
};

class DialogBackdropFilter final : public QObject {
public:
    explicit DialogBackdropFilter(QApplication &app) : QObject(&app) {
        app.installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        const auto type = event->type();
        if (type != QEvent::Show && type != QEvent::Hide && type != QEvent::Resize
            && type != QEvent::ZOrderChange) {
            return false;
        }

        auto *widget = qobject_cast<QWidget *>(watched);
        if (!widget) {
            return false;
        }

        if (!widget->isWindow()) {
            if (type == QEvent::Show || type == QEvent::ZOrderChange) {
                raiseAboveSibling(*widget);
            }
        } else if (type == QEvent::Resize) {
            if (auto *backdrop = DialogBackdrop::findIn(*widget)) {
                backdrop->fitWindow();
            }
        } else if (!event->spontaneous()) {
            if (type == QEvent::Show) {
                if (auto *dialog = qobject_cast<QDialog *>(widget)) {
                    showBackdrop(*dialog);
                    connectDialogFeedback(*dialog);
                }
            } else if (type == QEvent::Hide) {
                removeBackdrop(widget);
            }
        }

        return false;
    }

private:
    void connectDialogFeedback(QDialog &dialog) {
        if (dialog.property(customBackdropProperty).toBool() || qobject_cast<QFileDialog *>(&dialog)) {
            return;
        }
        connect(&dialog, &QDialog::finished, this, &DialogBackdropFilter::playDialogFinished,
                Qt::UniqueConnection);
    }

    void playDialogFinished(const int result) {
        if (sender() == dialogClosingOnOutsideClick) return;

        using Cue = SoundFeedback::Cue;
        if (const auto *box = qobject_cast<QMessageBox *>(sender())) {
            if (box->buttons().size() <= 1) return;
            switch (box->buttonRole(box->clickedButton())) {
                case QMessageBox::AcceptRole:
                case QMessageBox::YesRole:
                case QMessageBox::DestructiveRole:
                    SoundFeedback::instance().play(Cue::DialogSucceeded);
                    break;
                default:
                    break;
            }
        } else if (result == QDialog::Accepted) {
            SoundFeedback::instance().play(Cue::DialogSucceeded);
        }
    }

    static void raiseAboveSibling(QWidget &widget) {
        auto *parent = widget.parentWidget();
        if (parent && parent->isWindow()) {
            if (auto *backdrop = DialogBackdrop::findIn(*parent); backdrop && backdrop != &widget) {
                backdrop->raise();
            }
        }
    }

    void showBackdrop(QDialog &dialog) {
        if (dialog.property(customBackdropProperty).toBool() || backdrops.contains(&dialog)) {
            return;
        }
        const bool lighter = dialog.property(dialogFrameProperty).toBool();
        if (auto *backdrop = DialogBackdrop::acquire(dialog.parentWidget(), lighter)) {
            backdrops.insert(&dialog, {backdrop, lighter});
            connect(&dialog, &QObject::destroyed, this, &DialogBackdropFilter::removeBackdrop, Qt::UniqueConnection);
        }
    }

    void removeBackdrop(QObject *dialog) {
        const auto entry = backdrops.take(dialog);
        if (entry.backdrop) {
            entry.backdrop->release(entry.lighter);
        }
    }

    struct BackdropEntry {
        QPointer<DialogBackdrop> backdrop;
        bool lighter = false;
    };
    QHash<QObject *, BackdropEntry> backdrops;
};

auto showFileDialogBackdrop(QWidget *parent) {
    const QPointer<DialogBackdrop> backdrop = DialogBackdrop::acquire(parent);
    if (backdrop) {
        // Paint before the native file chooser enters its own event loop.
        backdrop->repaint();
    }
    return qScopeGuard([backdrop] {
        if (backdrop) {
            backdrop->release();
        }
    });
}

class DialogInputFilter final : public QObject {
public:
    DialogInputFilter(QDialog &dialog, const bool acceptOnOutsideClick)
        : dialog(dialog), acceptOnOutsideClick(acceptOnOutsideClick) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        const auto type = event->type();
        if (type != QEvent::MouseButtonPress && type != QEvent::FocusIn) {
            return false;
        }

        auto *widget = qobject_cast<QWidget *>(watched);
        if (!widget) {
            return false;
        }

        if (type == QEvent::FocusIn) {
            auto *parent = dialog.parentWidget();
            if (dialog.isVisible() && parent && widget->window() == parent->window()) {
                dialog.activateWindow();
                return true;
            }
            return false;
        }

        if (belongsToDialog(widget) || widget->window()->windowType() == Qt::Popup) {
            return false;
        }

        // Transparent pixels can pass a click through to the window underneath.
        const auto *click = static_cast<QMouseEvent *>(event);
        if (dialog.testAttribute(Qt::WA_TranslucentBackground)
            && dialog.frameGeometry().contains(click->globalPosition().toPoint())) {
            return true;
        }

        const QScopedValueRollback closingOnOutsideClick(dialogClosingOnOutsideClick, &dialog);
        acceptOnOutsideClick ? dialog.accept() : dialog.reject();
        return true;
    }

private:
    bool belongsToDialog(QWidget *widget) const {
        for (QWidget *current = widget; current; current = current->parentWidget()) {
            if (current == &dialog) {
                return true;
            }
        }
        return false;
    }

    QDialog &dialog;
    bool acceptOnOutsideClick;
};

QWidget *wrapDialogContent(QDialog &dialog) {
    auto *content = new QWidget(&dialog);
    if (auto *layout = dialog.layout()) {
        content->setLayout(layout);
        const int margin = Theme::metric("spaceXl");
        layout->setContentsMargins(margin, margin, margin, margin);
        layout->setSpacing(Theme::metric("spaceLg"));
    }
    return content;
}

void installDialogFrame(QDialog &dialog, QWidget *content, QDialogButtonBox *buttons, const int minimumWidth) {
    const QSize initialSize = dialog.size();
    const bool preserveSize = dialog.testAttribute(Qt::WA_Resized);
    dialog.setWindowFlag(Qt::FramelessWindowHint);
    dialog.setAttribute(Qt::WA_TranslucentBackground);
    dialog.setProperty(dialogFrameProperty, true);

    auto *frame = new DialogFrame(dialog);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(frame);

    auto *panel = frame->surface();
    auto *panelLayout = new QVBoxLayout(panel);
    const int border = Theme::metric("dialogFrameBorderWidth");
    panelLayout->setContentsMargins(border, border, border, border);
    panelLayout->setSpacing(0);
    panelLayout->addWidget(content, 1);

    if (buttons) {
        auto *footer = new QWidget(panel);
        footer->setObjectName("dialogFooter");
        footer->setAttribute(Qt::WA_StyledBackground);
        auto *footerLayout = new QVBoxLayout(footer);
        const int horizontal = Theme::metric("spaceXl");
        const int vertical = Theme::metric("spaceMd");
        footerLayout->setContentsMargins(horizontal, vertical + Theme::metric("borderWidth"), horizontal, vertical);
        for (auto *button : buttons->buttons()) {
            const auto role = buttons->buttonRole(button);
            button->setProperty("dialogPrimary",
                role == QDialogButtonBox::AcceptRole || role == QDialogButtonBox::YesRole);
        }
        footerLayout->addWidget(buttons);
        panelLayout->addWidget(footer);
    }

    auto *titleBar = new DialogTitleBar(dialog, panel);
    panelLayout->insertWidget(0, titleBar);
    frame->setStyleSheet(Theme::style(Theme::dialogFrame));

    const int inset = frame->shadowWidth() + 2 * border;
    dialog.setMinimumWidth(minimumWidth + inset);
    layout->activate();
    const QSize extra = preserveSize ? QSize(inset, inset + titleBar->height()) : QSize(0, 0);
    dialog.resize((initialSize + extra).expandedTo(dialog.minimumSizeHint()));
}
}

void installDialogBackdrop(QApplication &app) {
    new DialogBackdropFilter(app);
}

void useCustomDialogBackdrop(QDialog &dialog) {
    dialog.setProperty(customBackdropProperty, true);
}

QString showOpenFileDialog(
    QWidget *parent, const QString &title, const QString &directory, const QString &filter
) {
    const auto backdrop = showFileDialogBackdrop(parent);
    const auto selected = QFileDialog::getOpenFileName(parent, title, directory, filter);
    if (!selected.isEmpty()) SoundFeedback::instance().play(SoundFeedback::Cue::DialogSucceeded);
    return selected;
}

QString showMediaFileDialog(QWidget *parent, const QString &title, const MediaFileType type) {
    const QString images = "*.jpg *.jpeg *.png *.gif *.bmp *.webp";
    const QString videos = "*.mp4 *.m4v *.mov *.mkv *.webm *.avi";
    const auto filter = type == MediaFileType::Image ? QString("Bilder (%1)").arg(images)
        : QString("Bilder und Videos (%1 %2)").arg(images, videos);
    return showOpenFileDialog(parent, title, {}, filter + ";;Alle Dateien (*)");
}

QString showSaveFileDialog(QWidget *parent, const QString &title, const QString &path) {
    const auto backdrop = showFileDialogBackdrop(parent);
    const auto selected = QFileDialog::getSaveFileName(parent, title, path);
    if (!selected.isEmpty()) SoundFeedback::instance().play(SoundFeedback::Cue::DialogSucceeded);
    return selected;
}

QToolButton *createRemoveButton(QWidget *parent, const QString &label) {
    auto *button = new QToolButton(parent);
    button->setProperty("formRemove", true);
    button->setIcon(Icons::get(Icons::Delete));
    button->setIconSize(Theme::iconSize("iconStandard"));
    button->setAccessibleName(label);
    button->setToolTip(label);
    const int size = Theme::metric("formFieldHeight");
    button->setFixedSize(size, size);
    return button;
}

void prepareFormDialog(QDialog &dialog, QDialogButtonBox &buttons, const int minimumWidth) {
    dialog.layout()->removeWidget(&buttons);
    auto *content = wrapDialogContent(dialog);

    const auto forms = content->findChildren<QFormLayout *>();
    for (auto *form : forms) {
        form->setRowWrapPolicy(QFormLayout::WrapAllRows);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setVerticalSpacing(Theme::metric("spaceSm"));
        for (int row = 0; row < form->rowCount(); ++row) {
            if (auto *label = form->itemAt(row, QFormLayout::LabelRole)) {
                label->widget()->setProperty("formLabel", true);
            }
        }
    }
    const auto lineEdits = content->findChildren<QLineEdit *>();
    for (auto *field : lineEdits) {
        if (qobject_cast<QAbstractSpinBox *>(field->parentWidget())) {
            continue;
        }
        field->setProperty("formField", true);
        field->setMinimumHeight(Theme::metric("formFieldHeight"));
    }
    const auto plainTextEdits = content->findChildren<QPlainTextEdit *>();
    for (auto *field : plainTextEdits) {
        field->setProperty("formField", true);
    }
    const auto textEdits = content->findChildren<QTextEdit *>();
    for (auto *field : textEdits) {
        field->setProperty("formField", true);
    }
    const auto contentButtons = content->findChildren<QPushButton *>();
    for (auto *button : contentButtons) {
        button->setProperty("formAction", true);
    }

    content->setStyleSheet(Theme::style(Theme::formDialog));
    buttons.setObjectName("formDialogActions");
    installDialogFrame(dialog, content, &buttons, minimumWidth);
}

void prepareDialog(QDialog &dialog, QDialogButtonBox *buttons, const int minimumWidth) {
    auto *content = wrapDialogContent(dialog);

    const auto forms = content->findChildren<QFormLayout *>();
    for (QFormLayout *form : forms) {
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setHorizontalSpacing(Theme::metric("spaceLg"));
        form->setVerticalSpacing(Theme::metric("spaceMd"));
    }

    const auto lineEdits = content->findChildren<QLineEdit *>();
    for (QLineEdit *edit : lineEdits) {
        edit->setMinimumHeight(28);
    }
    const auto contentButtons = content->findChildren<QPushButton *>();
    for (QPushButton *button : contentButtons) {
        button->setMinimumSize(90, 30);
    }

    installDialogFrame(dialog, content, buttons, minimumWidth);
}

int execDialog(QDialog &dialog, const bool acceptOnOutsideClick) {
    DialogInputFilter inputFilter(dialog, acceptOnOutsideClick);
    QApplication::instance()->installEventFilter(&inputFilter);

    QEventLoop eventLoop;
    QObject::connect(&dialog, &QDialog::finished, &eventLoop, &QEventLoop::quit);
    dialog.setWindowModality(Qt::NonModal);
    dialog.show();
    dialog.raise();
    dialog.activateWindow();
    eventLoop.exec(QEventLoop::DialogExec);

    QApplication::instance()->removeEventFilter(&inputFilter);
    return dialog.result();
}

std::optional<QString> showTextInputDialog(
    QWidget *parent,
    const QString &title,
    const QString &label,
    const QString &acceptText,
    const QString &initialValue
) {
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    auto *form = new QFormLayout(&dialog);
    auto *field = new QLineEdit(initialValue, &dialog);
    form->addRow(label, field);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(acceptText);
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons);
    field->setFocus();
    field->selectAll();

    if (execDialog(dialog) != QDialog::Accepted) {
        return std::nullopt;
    }
    return field->text();
}

#include "DialogUtils.moc"
