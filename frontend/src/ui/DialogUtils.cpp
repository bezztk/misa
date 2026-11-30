#include "DialogUtils.h"
#include "resources/Icons.h"
#include "Theme.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QEventLoop>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

namespace {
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
