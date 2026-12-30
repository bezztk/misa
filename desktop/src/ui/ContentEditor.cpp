#include "ContentEditor.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"
#include "Theme.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTextCursor>

namespace {
std::optional<int> selectTask(ApiClient &apiClient, QWidget *parent) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Entity verlinken");
    auto *form = new QFormLayout(&dialog);
    auto *type = new QComboBox(&dialog);
    type->setPlaceholderText("Typ auswählen");
    type->addItem("Aufgabe");
    type->setCurrentIndex(-1);
    form->addRow("Entity-Typ", type);

    auto *search = new QLineEdit(&dialog);
    search->setStyleSheet(Theme::style(Theme::searchField));
    search->setPlaceholderText("Aufgaben suchen");
    search->setAccessibleName("Aufgaben suchen");
    search->setEnabled(false);
    form->addRow(search);

    auto *list = new QListWidget(&dialog);
    list->setAccessibleName("Aufgaben");
    list->setEnabled(false);
    form->addRow(list);

    auto *status = new QLabel(&dialog);
    status->hide();
    form->addRow(status);

    auto *buttons = new QDialogButtonBox(&dialog);
    auto *insert = buttons->addButton("Einfügen", QDialogButtonBox::AcceptRole);
    auto *cancel = buttons->addButton("Abbrechen", QDialogButtonBox::RejectRole);
    insert->setEnabled(false);
    insert->setDefault(true);
    cancel->setAutoDefault(false);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(list, &QListWidget::currentItemChanged, insert, [insert](QListWidgetItem *item) {
        insert->setEnabled(item && !item->isHidden());
    });
    QObject::connect(list, &QListWidget::itemActivated, insert, &QPushButton::click);

    QObject::connect(search, &QLineEdit::textChanged, &dialog, [list, status](const QString &text) {
        const QString query = text.trimmed();
        bool matches = false;
        for (int row = 0; row < list->count(); ++row) {
            auto *item = list->item(row);
            const bool match = item->text().contains(query, Qt::CaseInsensitive);
            item->setHidden(!match);
            matches |= match;
        }
        if (list->currentItem() && list->currentItem()->isHidden()) {
            list->setCurrentRow(-1);
        }
        status->setText("Keine passenden Aufgaben.");
        status->setVisible(!matches);
    });

    QObject::connect(type, &QComboBox::currentIndexChanged, &dialog,
        [&apiClient, &dialog, search, list, status](const int index) {
            if (index < 0) {
                return;
            }
            status->setText("Aufgaben werden geladen …");
            status->show();
            apiClient.getTasks(dialog, [search, list, status](auto tasks) {
                if (!tasks) {
                    status->setText("Aufgaben konnten nicht geladen werden.");
                    return;
                }
                if (tasks->empty()) {
                    status->setText("Keine Aufgaben vorhanden.");
                    return;
                }
                for (const Task &task : *tasks) {
                    auto *item = new QListWidgetItem(task.name, list);
                    item->setData(Qt::UserRole, task.id);
                }
                status->hide();
                list->setEnabled(true);
                search->setEnabled(true);
                search->setFocus();
            });
        });

    prepareFormDialog(dialog, *buttons);
    type->setFocus();
    if (dialog.exec() == QDialog::Accepted && list->currentItem()) {
        return list->currentItem()->data(Qt::UserRole).toInt();
    }
    return std::nullopt;
}
}

ContentEditor::ContentEditor(ApiClient &apiClient, const QString &text, QWidget *parent)
    : QPlainTextEdit(text, parent), apiClient(apiClient) {}

void ContentEditor::keyPressEvent(QKeyEvent *event) {
    if (!isReadOnly() && event->key() == Qt::Key_K && event->modifiers() == Qt::ControlModifier) {
        event->accept();
        if (!event->isAutoRepeat()) {
            insertEntityReference();
        }
        return;
    }
    QPlainTextEdit::keyPressEvent(event);
}

void ContentEditor::insertEntityReference() {
    QTextCursor cursor = textCursor();
    if (const auto id = selectTask(apiClient, this)) {
        cursor.clearSelection();
        cursor.insertText(QStringLiteral("[[%1]]").arg(*id));
        setTextCursor(cursor);
    }
    setFocus();
}
