#include "ViewTemplate.h"

#include "ListUi.h"
#include "Theme.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QSizePolicy>
#include <QVBoxLayout>

ViewTemplate::ViewTemplate(const QString &searchLabel, QWidget *parent)
    : QWidget(parent), viewLayout(new QVBoxLayout(this)) {
    viewLayout->setContentsMargins(0, 0, 0, 0);
    viewLayout->setSpacing(0);

    if (!searchLabel.isEmpty()) {
        auto *toolbar = new QFrame(this);
        toolbar->setObjectName("viewTemplateToolbar");
        toolbar->setStyleSheet(Theme::style(Theme::viewToolbar));
        toolbar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        viewLayout->addWidget(toolbar);

        auto *toolbarLayout = new QHBoxLayout(toolbar);
        const int horizontal = Theme::metric("spaceXl");
        const int vertical = Theme::metric("spaceSm");
        toolbarLayout->setContentsMargins(horizontal, vertical, horizontal, vertical);
        toolbarLayout->setSpacing(vertical);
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
