#include "IconAppearanceEditor.h"

#include "IconPicker.h"
#include "Theme.h"
#include "resources/Icons.h"

#include <QColorDialog>
#include <QHBoxLayout>
#include <QPalette>
#include <QPushButton>

#include <utility>

QIcon IconAppearance::rendered() const {
    if (!color.isValid() || original.isNull()) return original;
    return Icons::tinted(original.pixmap(QSize(128, 128)), color);
}

IconAppearanceEditor::IconAppearanceEditor(ApiClient &apiClient, IconAppearance appearance, QWidget *parent)
    : QWidget(parent), current(std::move(appearance)) {
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    chooseIcon = new QPushButton(this);
    chooseColor = new QPushButton("Icon-Farbe wählen", this);
    resetColor = new QPushButton("Originalfarben", this);
    layout->addWidget(chooseIcon, 1);
    layout->addWidget(chooseColor);
    layout->addWidget(resetColor);
    setFocusProxy(chooseIcon);

    connect(chooseIcon, &QPushButton::clicked, this, [this, &apiClient] {
        if (const auto selection = pickIcon(apiClient, this, current.id)) {
            current.id = selection->id;
            current.original = selection->icon;
            if (!current.id) current.color = QColor{};
            refresh();
        }
    });
    connect(chooseColor, &QPushButton::clicked, this, [this] {
        const QColor initial = current.color.isValid() ? current.color : palette().color(QPalette::ButtonText);
        const QColor color = QColorDialog::getColor(initial, this, "Icon-Farbe wählen");
        if (color.isValid()) {
            current.color = color;
            refresh();
        }
    });
    connect(resetColor, &QPushButton::clicked, this, [this] {
        current.color = QColor{};
        refresh();
    });
    refresh();
}

void IconAppearanceEditor::refresh() {
    chooseIcon->setText(current.id ? "Icon ändern" : "Icon auswählen");
    chooseIcon->setIcon(current.rendered());
    chooseColor->setEnabled(current.id != 0);
    resetColor->setEnabled(current.color.isValid());

    QIcon swatch;
    if (current.color.isValid()) {
        QPixmap color(Theme::iconSize("iconStandard"));
        color.fill(current.color);
        swatch = QIcon(color);
    }
    chooseColor->setIcon(swatch);
}
