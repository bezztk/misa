#include "NutritionView.h"

#include "ListUi.h"
#include "Theme.h"
#include "UiLocale.h"
#include "WorkspaceSplitter.h"
#include "../api/ApiClient.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QPainter>
#include <QScrollArea>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {
constexpr int MacrosRole = Qt::UserRole;
constexpr int FoodIdRole = Qt::UserRole + 1;

QString grams(const std::optional<double> value) {
    return value ? germanUiLocale().toString(*value, 'g', 4) + " g" : QStringLiteral("–");
}

class FoodDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return {0, 52};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        paintListItemState(*painter, option.rect, option);

        const int inset = Theme::metric("spaceXl");
        const int padding = Theme::metric("spaceXs");
        auto line = option.rect.adjusted(inset, padding, -inset, -padding);
        line.setHeight(line.height() / 2);
        auto font = option.font;
        font.setPixelSize(Theme::metric("fontBody"));
        font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(option.palette.text().color());
        const auto title = QFontMetrics(font).elidedText(index.data().toString(), Qt::ElideRight, line.width());
        painter->drawText(line, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, title);

        line.translate(0, line.height());
        font = option.font;
        font.setPixelSize(Theme::metric("fontCaption"));
        painter->setFont(font);
        painter->setPen(Theme::color("textSecondary"));
        const auto macros = QFontMetrics(font).elidedText(
            index.data(MacrosRole).toString(), Qt::ElideRight, line.width()
        );
        painter->drawText(line, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, macros);
        painter->restore();
    }
};

QLabel *addText(QVBoxLayout &layout, const QString &text) {
    auto *label = new QLabel(text, layout.parentWidget());
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout.addWidget(label);
    return label;
}

QVBoxLayout &addSection(QVBoxLayout &layout, const QString &title, const QString &value = {}) {
    auto *row = new QHBoxLayout;
    auto *button = new QToolButton(layout.parentWidget());
    button->setText(title);
    button->setToolTip(title);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setArrowType(Qt::RightArrow);
    button->setAutoRaise(true);
    button->setCheckable(true);
    button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    row->addWidget(button, 1);
    if (!value.isEmpty()) {
        auto *label = new QLabel(value, layout.parentWidget());
        label->setTextFormat(Qt::PlainText);
        label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(label);
    }
    layout.addLayout(row);

    auto *content = new QWidget(layout.parentWidget());
    auto *children = new QVBoxLayout(content);
    const int inset = Theme::metric("spaceLg");
    children->setContentsMargins(inset, 0, 0, inset);
    layout.addWidget(content);
    content->hide();
    QObject::connect(button, &QToolButton::toggled, content, [button, content](const bool expanded) {
        button->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        content->setVisible(expanded);
    });
    return *children;
}

QString displayValue(const FoodComponent &component) {
    if (component.amountPer100g) {
        return germanUiLocale().toString(*component.amountPer100g, 'g', 15) + " " + component.unit;
    }
    return component.valueMarker.isEmpty() ? QStringLiteral("–") : component.valueMarker;
}

QString valueExplanation(const FoodComponent &component) {
    const auto &marker = component.valueMarker;
    if (marker == "TR") return QStringLiteral("Spuren");
    if (marker == "<LOD") return QStringLiteral("Unter der Nachweisgrenze");
    if (marker == "<LOQ") return QStringLiteral("Unter der Bestimmungsgrenze");
    if (marker == "<LOD or <LOQ") return QStringLiteral("Unter der Nachweis- oder Bestimmungsgrenze");
    return QStringLiteral("Kein Mess- oder Zahlenwert angegeben");
}

void addComponent(QVBoxLayout &layout, const FoodComponent &component) {
    auto &details = addSection(layout, component.nameDe, displayValue(component));
    QStringList groupNames;
    for (const auto &group : component.groups) {
        groupNames.append(QStringLiteral("%1 (%2)").arg(group.nameDe, group.nameEn));
    }
    QStringList fields{
        QStringLiteral("Englischer Name · %1").arg(component.nameEn),
        QStringLiteral("Komponenten-Code · %1").arg(component.code),
        QStringLiteral("Einheit · %1").arg(component.unit),
        QStringLiteral("Sortierposition · %1").arg(component.sortOrder),
        QStringLiteral("Gruppen · %1").arg(groupNames.join(QStringLiteral("; "))),
    };
    if (!component.amountPer100g) {
        fields.append(valueExplanation(component));
    }
    if (!component.valueMarker.isEmpty()) {
        fields.append(QStringLiteral("Originalkennzeichen · %1").arg(component.valueMarker));
    }
    if (!component.provenance.isEmpty()) {
        fields.append(QStringLiteral("Datenherkunft · %1").arg(component.provenance));
    }
    if (!component.reference.isEmpty()) {
        fields.append(QStringLiteral("Referenz · %1").arg(component.reference));
    }
    if (!component.formula.isEmpty()) {
        fields.append(QStringLiteral("Formel · %1").arg(component.formula));
    }
    if (!component.formulaApplication.isEmpty()) {
        fields.append(QStringLiteral("Formelanwendung · %1").arg(component.formulaApplication));
    }
    addText(details, fields.join(u'\n'));
}
}

NutritionView::NutritionView(ApiClient &apiClient, QWidget *parent) : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *toolbar = new QHBoxLayout;
    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
    toolbar->setContentsMargins(horizontal, vertical, horizontal, vertical);
    toolbar->setSpacing(vertical);
    layout->addLayout(toolbar);
    search = addSearchField(*toolbar, "Lebensmittel suchen");

    count = new QLabel(this);
    count->setContentsMargins(horizontal, 0, horizontal, vertical);
    layout->addWidget(count);

    splitter = new WorkspaceSplitter(Qt::Horizontal, this);
    layout->addWidget(splitter, 1);
    list = new QListWidget(splitter);
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setMouseTracking(true);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setItemDelegate(new FoodDelegate(list));
    splitter->addWidget(list);

    detail = new QScrollArea(splitter);
    detail->setAccessibleName("Lebensmitteldetails");
    detail->setWidgetResizable(true);
    detail->setFrameShape(QFrame::NoFrame);
    splitter->addWidget(detail);
    detail->hide();

    connect(search, &QLineEdit::textChanged, this, &NutritionView::loadFoods);
    const auto activate = [this](const QListWidgetItem *item) {
        selectFood(item->data(FoodIdRole).toInt());
    };
    connect(list, &QListWidget::itemClicked, this, activate);
    connect(list, &QListWidget::itemActivated, this, activate);
    loadFoods();
}

void NutritionView::loadFoods() {
    list->clear();
    count->setText("0 Lebensmittel");
    apiClient.getFoods(search->text().trimmed(), *this, [this, request = ++listRequestId](auto foods) {
        if (request != listRequestId) {
            return;
        }
        if (!foods) {
            count->setText("0 Lebensmittel · Laden fehlgeschlagen");
            return;
        }

        count->setText(QStringLiteral("%1 Lebensmittel").arg(foods->size()));
        for (const auto &food : *foods) {
            const auto macros = QStringLiteral("Protein %1 · Fett %2 · Kohlenhydrate %3")
                .arg(grams(food.protein), grams(food.fat), grams(food.carbohydrates));
            auto *item = new QListWidgetItem(food.name, list);
            item->setData(FoodIdRole, food.id);
            item->setData(MacrosRole, macros);
            item->setData(Qt::AccessibleTextRole, food.name + "\n" + macros);
            item->setToolTip(macros);
            if (food.id == selectedFoodId) {
                list->setCurrentItem(item);
            }
        }
    });
}

void NutritionView::selectFood(const int foodId) {
    if (foodId == selectedFoodId) {
        return;
    }
    selectedFoodId = foodId;
    if (detail->isHidden()) {
        detail->show();
        const int width = splitter->width();
        splitter->setSizes({width * 2 / 5, width * 3 / 5});
    }
    detail->setWidget(new QLabel("Lebensmitteldetails werden geladen …"));
    apiClient.getFoodDetails(foodId, *this, [this, request = ++detailRequestId](auto food) {
        if (request != detailRequestId) {
            return;
        }
        if (!food) {
            selectedFoodId = 0;
            detail->setWidget(new QLabel("Lebensmitteldetails konnten nicht geladen werden."));
            return;
        }
        showDetails(*food);
    });
}

void NutritionView::showDetails(const FoodDetails &food) {
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    const int inset = Theme::metric("spaceXl");
    layout->setContentsMargins(inset, inset, inset, inset);
    layout->setSizeConstraint(QLayout::SetMinimumSize);

    auto *title = addText(*layout, food.nameDe);
    auto font = title->font();
    font.setPixelSize(Theme::metric("fontTitle"));
    font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    title->setFont(font);
    addText(*layout, food.nameEn);
    addText(*layout, QStringLiteral("BLS-Code %1 · BLS 4.0 · Max Rubner-Institut").arg(food.blsCode));
    addText(*layout, "Je 100 g essbarer Anteil");
    if (!food.note.isEmpty()) {
        addText(*layout, food.note);
    }

    QStringList overview;
    for (const auto *code : {"ENERCC", "ENERCJ", "PROT625", "FAT", "CHO", "FIBT"}) {
        const auto component = std::ranges::find_if(food.components, [code](const auto &entry) {
            return entry.code == QLatin1String(code);
        });
        if (component != food.components.end()) {
            overview.append(QStringLiteral("%1 · %2").arg(component->nameDe, displayValue(*component)));
        }
    }
    addText(*layout, overview.join(u'\n'));

    struct Group {
        QString nameEn;
        std::vector<const FoodComponent *> components;
    };
    QMap<QString, Group> groups;
    for (const auto &component : food.components) {
        for (const auto &membership : component.groups) {
            auto &group = groups[membership.nameDe];
            group.nameEn = membership.nameEn;
            group.components.push_back(&component);
        }
    }
    for (auto group = groups.cbegin(); group != groups.cend(); ++group) {
        auto &section = addSection(*layout, group.key());
        addText(section, group->nameEn);
        for (const auto *component : group->components) {
            addComponent(section, *component);
        }
    }
    layout->addStretch();
    detail->setWidget(content);
}
