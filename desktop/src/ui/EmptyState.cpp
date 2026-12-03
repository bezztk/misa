#include "EmptyState.h"
#include "Theme.h"

#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

EmptyState::EmptyState(
    const QIcon &icon, const QString &title, const QString &description, QWidget *parent
) : QWidget(parent), layout(new QVBoxLayout(this)) {
    const int inset = Theme::metric("spaceXl");
    layout->setContentsMargins(inset, inset, inset, inset);
    layout->setSpacing(Theme::metric("spaceMd"));
    layout->addStretch();

    auto *iconLabel = new QLabel(this);
    iconLabel->setPixmap(icon.pixmap(QSize(44, 44), devicePixelRatioF()));
    layout->addWidget(iconLabel, 0, Qt::AlignHCenter);

    auto *titleLabel = new QLabel(title, this);
    titleLabel->setTextFormat(Qt::PlainText);
    titleLabel->setAlignment(Qt::AlignCenter);
    titleLabel->setWordWrap(true);
    titleLabel->setStyleSheet(Theme::style(
        "color: ${textPrimary}; font-size: ${fontSection}px; font-weight: ${fontWeightEmphasis};"
    ));
    layout->addWidget(titleLabel);

    auto *descriptionLabel = new QLabel(description, this);
    descriptionLabel->setTextFormat(Qt::PlainText);
    descriptionLabel->setAlignment(Qt::AlignCenter);
    descriptionLabel->setWordWrap(true);
    descriptionLabel->setStyleSheet(Theme::style("color: ${textSecondary}; font-size: ${fontBody}px;"));
    layout->addWidget(descriptionLabel);
    layout->addStretch();
}

QPushButton *EmptyState::addAction(const QIcon &icon, const QString &text) {
    auto *button = new QPushButton(icon, text, this);
    button->setProperty("formAction", true);
    button->setProperty("formPrimary", true);
    button->setIconSize(Theme::iconSize("iconSmall"));
    button->setStyleSheet(Theme::style(Theme::formDialog));
    layout->insertWidget(layout->count() - 1, button, 0, Qt::AlignHCenter);
    return button;
}
