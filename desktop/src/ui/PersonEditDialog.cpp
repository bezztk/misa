#include "PersonEditDialog.h"

#include "DateTimePicker.h"
#include "DialogUtils.h"
#include "resources/Icons.h"
#include "../api/ApiClient.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {
DateTimeButton *addDateField(QFormLayout &form, const QString &label, const QDate &initial) {
    auto *row = new QWidget(form.parentWidget());
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *date = new DateTimeButton(label, initial.startOfDay(), row, DateTimeButton::Mode::Date);
    auto *clear = createRemoveButton(row, label + " entfernen");
    clear->setEnabled(initial.isValid());
    QObject::connect(clear, &QToolButton::clicked, date, [date] { date->setDateTime({}); });
    QObject::connect(date, &DateTimeButton::dateTimeChanged, clear, [date, clear] {
        clear->setEnabled(date->dateTime().isValid());
    });
    layout->addWidget(date, 1);
    layout->addWidget(clear);
    row->setFocusProxy(date);
    form.addRow(label, row);
    return date;
}

struct AccountRow {
    int id;
    QWidget *widget;
    QLineEdit *platform;
    QLineEdit *username;
    QLineEdit *url;
};

QLineEdit *accountField(QWidget *parent, const QString &label, const QString &text) {
    auto *field = new QLineEdit(text, parent);
    field->setPlaceholderText(label);
    field->setAccessibleName(label);
    field->setProperty("formField", true);
    field->setMinimumHeight(Theme::metric("formFieldHeight"));
    return field;
}
}

void showPersonEditDialog(QWidget *parent, ApiClient &apiClient, Person person) {
    QDialog dialog(parent);
    const bool creating = person.id == 0;
    dialog.setWindowTitle(creating ? "Person erstellen" : "Person bearbeiten");
    dialog.resize(740, 670);

    auto *layout = new QVBoxLayout(&dialog);
    auto *scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    layout->addWidget(scroll);
    auto *content = new QWidget(scroll);
    scroll->setWidget(content);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, Theme::metric("spaceSm"), 0);
    contentLayout->setSpacing(Theme::metric("spaceMd"));
    auto *columns = new QHBoxLayout;
    columns->setSpacing(Theme::metric("spaceLg"));
    contentLayout->addLayout(columns);
    auto *identity = new QFormLayout;
    auto *contact = new QFormLayout;
    columns->addLayout(identity, 1);
    columns->addLayout(contact, 1);

    const auto textField = [content](QFormLayout &form, const QString &label, const QString &initial) {
        auto *field = new QLineEdit(initial, content);
        form.addRow(label, field);
        return field;
    };

    auto *category = new QComboBox(content);
    category->setPlaceholderText("Kategorie auswählen");
    const auto loadCategories = [&apiClient, category] {
        const int selectedId = category->currentData().toInt();
        category->clear();
        for (const auto &item : apiClient.metadata().personCategories) {
            category->addItem(item.name, item.id);
        }
        category->setCurrentIndex(category->findData(selectedId));
    };
    loadCategories();
    category->setCurrentIndex(category->findData(person.categoryId));
    QObject::connect(&apiClient, &ApiClient::metadataReceived, &dialog, loadCategories);
    identity->addRow("Kategorie", category);

    const auto *displayName = textField(*identity, "Anzeigename", person.displayName);
    const auto *firstName = textField(*identity, "Vorname", person.firstName);
    const auto *lastName = textField(*identity, "Nachname", person.lastName);
    auto *birthDate = addDateField(*identity, "Geburtsdatum", person.birthDate);
    auto *deathDate = addDateField(*identity, "Sterbedatum", person.deathDate);
    auto *birthDateText = textField(*identity, "Ungefähre Geburt", person.birthDateText);
    auto *deathDateText = textField(*identity, "Ungefährer Tod", person.deathDateText);
    birthDateText->setPlaceholderText("z. B. um 1450");
    deathDateText->setPlaceholderText("z. B. 1500–1510");
    const auto chooseDatePrecision = [&dialog](DateTimeButton *date, QLineEdit *text) {
        QObject::connect(date, &DateTimeButton::dateTimeChanged, &dialog, [date, text] {
            if (date->dateTime().isValid()) text->clear();
        });
        QObject::connect(text, &QLineEdit::textChanged, &dialog, [date](const QString &value) {
            if (!value.trimmed().isEmpty()) date->setDateTime({});
        });
    };
    chooseDatePrecision(birthDate, birthDateText);
    chooseDatePrecision(deathDate, deathDateText);
    const auto *gender = textField(*identity, "Geschlecht", person.gender);
    const auto *birthplace = textField(*identity, "Geburtsort", person.birthplace);
    const auto *deathplace = textField(*identity, "Sterbeort", person.deathplace);
    const auto *nationality = textField(*contact, "Nationalität", person.nationality);
    const auto *email = textField(*contact, "E-Mail", person.email);
    const auto *phone = textField(*contact, "Telefonnummer", person.phoneNumber);
    const auto *residence = textField(*contact, "Wohnort", person.residence);
    const auto *address = textField(*contact, "Adresse", person.address);
    const auto *website = textField(*contact, "Website", person.website);
    auto *description = new QPlainTextEdit(person.description, content);
    description->setMinimumHeight(85);
    auto *descriptionForm = new QFormLayout;
    descriptionForm->addRow("Beschreibung", description);
    contentLayout->addLayout(descriptionForm);

    auto *accountsTitle = new QLabel("Social-Media-Konten", content);
    accountsTitle->setProperty("formLabel", true);
    contentLayout->addWidget(accountsTitle);
    auto *accountsLayout = new QVBoxLayout;
    contentLayout->addLayout(accountsLayout);
    std::vector<AccountRow> rows;
    const auto appendAccount = [&](const PersonSocialAccount &account) {
        auto *widget = new QWidget(content);
        auto *row = new QHBoxLayout(widget);
        row->setContentsMargins(0, 0, 0, 0);
        auto *platform = accountField(widget, "Plattform", account.platform);
        auto *username = accountField(widget, "Benutzername", account.username);
        auto *url = accountField(widget, "URL", account.url);
        auto *remove = createRemoveButton(widget, "Konto entfernen");
        row->addWidget(platform, 1);
        row->addWidget(username, 1);
        row->addWidget(url, 2);
        row->addWidget(remove);
        accountsLayout->addWidget(widget);
        rows.push_back({account.id, widget, platform, username, url});
        QObject::connect(remove, &QToolButton::clicked, widget, [&, widget] {
            std::erase_if(rows, [widget](const AccountRow &accountRow) {
                return accountRow.widget == widget;
            });
            accountsLayout->removeWidget(widget);
            widget->hide();
            widget->deleteLater();
        });
        return platform;
    };
    for (const auto &account : person.socialAccounts) {
        appendAccount(account);
    }
    auto *add = new QPushButton(Icons::get(Icons::Add), "Konto hinzufügen", content);
    contentLayout->addWidget(add, 0, Qt::AlignLeft);
    contentLayout->addStretch();
    QObject::connect(add, &QPushButton::clicked, &dialog, [&] {
        auto *platform = appendAccount({});
        platform->setFocus();
        scroll->ensureWidgetVisible(platform);
    });

    auto *status = new QLabel(&dialog);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText(creating ? "Erstellen" : "Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (category->currentIndex() < 0) {
            status->setText("Bitte eine Kategorie auswählen.");
            status->show();
            category->setFocus();
            return;
        }
        person.socialAccounts.clear();
        for (const auto &row : rows) {
            const QString platform = row.platform->text().trimmed();
            if (platform.isEmpty()) {
                status->setText("Bitte für jedes Social-Media-Konto eine Plattform eingeben.");
                status->show();
                row.platform->setFocus();
                scroll->ensureWidgetVisible(row.platform);
                return;
            }
            person.socialAccounts.push_back({row.id, platform, row.username->text(), row.url->text()});
        }
        person.categoryId = category->currentData().toInt();
        person.displayName = displayName->text();
        person.firstName = firstName->text();
        person.lastName = lastName->text();
        person.birthDate = birthDate->dateTime().date();
        person.deathDate = deathDate->dateTime().date();
        person.birthDateText = birthDateText->text();
        person.deathDateText = deathDateText->text();
        person.gender = gender->text();
        person.birthplace = birthplace->text();
        person.deathplace = deathplace->text();
        person.nationality = nationality->text();
        person.email = email->text();
        person.phoneNumber = phone->text();
        person.residence = residence->text();
        person.address = address->text();
        person.website = website->text();
        person.description = description->toPlainText();

        status->hide();
        content->setEnabled(false);
        buttons->setEnabled(false);
        apiClient.savePerson(person, [guard = QPointer(&dialog), content, buttons, status](const bool success) {
            if (!guard) {
                return;
            }
            if (success) {
                guard->accept();
                return;
            }
            content->setEnabled(true);
            buttons->setEnabled(true);
            status->setText("Die Person konnte nicht gespeichert werden.");
            status->show();
        });
    });

    prepareFormDialog(dialog, *buttons, 620);
    execDialog(dialog);
}
