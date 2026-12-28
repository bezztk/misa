#include "DialogUtils.h"
#include "SoundFeedback.h"
#include "../models/Person.h"
#include "resources/Icons.h"
#include "Theme.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QEventLoop>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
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
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

void addPersonChoices(QComboBox &choice, const std::vector<Person> &persons,
                      const std::function<bool(const Person &)> &includes) {
    QHash<QString, int> nameCounts;
    std::vector<const Person *> matches;
    for (const Person &person : persons) {
        ++nameCounts[person.listName()];
        if (includes(person)) matches.push_back(&person);
    }
    std::ranges::sort(matches, [](const Person *left, const Person *right) {
        return left->listName() < right->listName();
    });
    const auto icon = Icons::get(Icons::Person);
    for (const Person *person : matches) {
        const QString name = person->listName();
        const QString label = nameCounts.value(name) > 1
            ? QStringLiteral("%1 (#%2)").arg(name).arg(person->id) : name;
        choice.addItem(icon, label, person->id);
    }
}

namespace {
constexpr auto customBackdropProperty = "customDialogBackdrop";

class DialogBackdrop final : public QWidget {
    Q_OBJECT

public:
    static DialogBackdrop *findIn(const QWidget &window) {
        return window.findChild<DialogBackdrop *>(Qt::FindDirectChildrenOnly);
    }

    static DialogBackdrop *acquire(QWidget *parent) {
        if (!parent) {
            return nullptr;
        }

        QWidget *window = parent->window();
        if (auto *backdrop = findIn(*window)) {
            ++backdrop->dialogCount;
            return backdrop;
        }

        auto *backdrop = new DialogBackdrop(window);
        backdrop->setGeometry(window->rect());
        backdrop->show();
        return backdrop;
    }

    void release() {
        if (--dialogCount == 0) {
            delete this;
        }
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), Theme::color("dialogBackdrop"));
    }

private:
    explicit DialogBackdrop(QWidget *window) : QWidget(window) {
        // OutsideClickFilter and Qt modality handle input for the existing dialog paths.
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
    }

    int dialogCount = 1;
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
                backdrop->setGeometry(widget->rect());
            }
        } else if (!event->spontaneous()) {
            if (type == QEvent::Show) {
                if (auto *dialog = qobject_cast<QDialog *>(widget)) {
                    showBackdrop(*dialog);
                    playDialogOpened(*dialog);
                }
            } else if (type == QEvent::Hide) {
                removeBackdrop(widget);
            }
        }

        return false;
    }

private:
    void playDialogOpened(QDialog &dialog) {
        if (dialog.property(customBackdropProperty).toBool() || qobject_cast<QFileDialog *>(&dialog)) {
            return;
        }
        connect(&dialog, &QDialog::finished, this, &DialogBackdropFilter::playDialogFinished,
                Qt::UniqueConnection);
        SoundFeedback::instance().play(SoundFeedback::Cue::DialogOpened);
    }

    void playDialogFinished(const int result) {
        using Cue = SoundFeedback::Cue;
        if (const auto *box = qobject_cast<QMessageBox *>(sender())) {
            if (box->buttons().size() <= 1) return;
            switch (box->buttonRole(box->clickedButton())) {
                case QMessageBox::AcceptRole:
                case QMessageBox::YesRole:
                case QMessageBox::DestructiveRole:
                    SoundFeedback::instance().play(Cue::DialogSucceeded);
                    break;
                case QMessageBox::RejectRole:
                case QMessageBox::NoRole:
                    SoundFeedback::instance().play(Cue::DialogCancelled);
                    break;
                default:
                    break;
            }
        } else if (result == QDialog::Accepted || result == QDialog::Rejected) {
            SoundFeedback::instance().play(result == QDialog::Accepted ? Cue::DialogSucceeded : Cue::DialogCancelled);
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
        if (auto *backdrop = DialogBackdrop::acquire(dialog.parentWidget())) {
            backdrops.insert(&dialog, backdrop);
            connect(&dialog, &QObject::destroyed, this, &DialogBackdropFilter::removeBackdrop, Qt::UniqueConnection);
        }
    }

    void removeBackdrop(QObject *dialog) {
        const auto backdrop = backdrops.take(dialog);
        if (backdrop) {
            backdrop->release();
        }
    }

    QHash<QObject *, QPointer<DialogBackdrop>> backdrops;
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

class OutsideClickFilter final : public QObject {
public:
    OutsideClickFilter(QDialog &dialog, const bool acceptOnOutsideClick)
        : dialog(dialog), acceptOnOutsideClick(acceptOnOutsideClick) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() != QEvent::MouseButtonPress) {
            return false;
        }

        auto *widget = qobject_cast<QWidget *>(watched);
        if (!widget || belongsToDialog(widget)
            || widget->window()->windowType() == Qt::Popup) {
            return false;
        }

        // Transparent pixels can pass a click through to the window underneath.
        const auto *click = static_cast<QMouseEvent *>(event);
        if (dialog.testAttribute(Qt::WA_TranslucentBackground)
            && dialog.frameGeometry().contains(click->globalPosition().toPoint())) {
            return true;
        }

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
    auto &sounds = SoundFeedback::instance();
    sounds.play(SoundFeedback::Cue::DialogOpened);
    const auto selected = QFileDialog::getOpenFileName(parent, title, directory, filter);
    sounds.play(selected.isEmpty() ? SoundFeedback::Cue::DialogCancelled : SoundFeedback::Cue::DialogSucceeded);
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
    auto &sounds = SoundFeedback::instance();
    sounds.play(SoundFeedback::Cue::DialogOpened);
    const auto selected = QFileDialog::getSaveFileName(parent, title, path);
    sounds.play(selected.isEmpty() ? SoundFeedback::Cue::DialogCancelled : SoundFeedback::Cue::DialogSucceeded);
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
    dialog.setMinimumWidth(minimumWidth);
    auto *content = new QWidget(&dialog);
    content->setLayout(dialog.layout());
    const int margin = Theme::metric("spaceXl");
    const int bottomMargin = Theme::metric("spaceLg");
    content->layout()->setContentsMargins(margin, margin, margin, bottomMargin);
    content->layout()->setSpacing(Theme::metric("spaceLg"));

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

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(content, 1);

    auto *footer = new QFrame(&dialog);
    footer->setObjectName("formDialogFooter");
    auto *footerLayout = new QVBoxLayout(footer);
    footerLayout->setContentsMargins(margin, Theme::metric("spaceMd"), margin, bottomMargin);
    buttons.setObjectName("formDialogActions");
    const auto footerButtons = buttons.buttons();
    for (auto *button : footerButtons) {
        button->setProperty("formAction", true);
        if (buttons.buttonRole(button) == QDialogButtonBox::AcceptRole) {
            button->setProperty("formPrimary", true);
        }
    }
    footerLayout->addWidget(&buttons);
    layout->addWidget(footer);
    dialog.setStyleSheet(Theme::style(Theme::formDialog));
    layout->activate();
    dialog.resize(dialog.size().expandedTo(dialog.minimumSizeHint()));
}

void prepareDialog(QDialog &dialog, const int minimumWidth) {
    dialog.setMinimumWidth(minimumWidth);
    if (dialog.layout()) {
        const int margin = Theme::metric("spaceXl");
        dialog.layout()->setContentsMargins(margin, margin, margin, margin);
        dialog.layout()->setSpacing(Theme::metric("spaceLg"));
    }

    const auto forms = dialog.findChildren<QFormLayout *>();
    for (QFormLayout *form : forms) {
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setHorizontalSpacing(Theme::metric("spaceLg"));
        form->setVerticalSpacing(Theme::metric("spaceMd"));
    }

    const auto lineEdits = dialog.findChildren<QLineEdit *>();
    for (QLineEdit *edit : lineEdits) {
        edit->setMinimumHeight(28);
    }
    const auto buttons = dialog.findChildren<QPushButton *>();
    for (QPushButton *button : buttons) {
        button->setMinimumSize(90, 30);
    }

    if (dialog.layout()) {
        dialog.layout()->activate();
        dialog.resize(dialog.size().expandedTo(dialog.minimumSizeHint()));
    }
}

int execDialog(QDialog &dialog, const bool acceptOnOutsideClick) {
    OutsideClickFilter outsideClickFilter(dialog, acceptOnOutsideClick);
    QApplication::instance()->installEventFilter(&outsideClickFilter);

    QEventLoop eventLoop;
    QObject::connect(&dialog, &QDialog::finished, &eventLoop, &QEventLoop::quit);
    dialog.setWindowModality(Qt::NonModal);
    dialog.show();
    dialog.raise();
    dialog.activateWindow();
    eventLoop.exec(QEventLoop::DialogExec);

    QApplication::instance()->removeEventFilter(&outsideClickFilter);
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
