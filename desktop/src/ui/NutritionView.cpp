#include "NutritionView.h"

#include "ListUi.h"
#include "Theme.h"
#include "UiLocale.h"
#include "WorkspaceSplitter.h"
#include "../api/ApiClient.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>

namespace {
constexpr int MacrosRole = Qt::UserRole;
constexpr int FoodIdRole = Qt::UserRole + 1;

QString formatAmount(const std::optional<double> value, const QString &unit, const int precision) {
    return value ? germanUiLocale().toString(*value, 'g', precision) + " " + unit : QStringLiteral("–");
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

QLabel *detailLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

QString displayValue(const FoodComponent &component, const int precision = 15) {
    if (!component.valueMarker.isEmpty() && component.valueMarker != "-") {
        return component.valueMarker;
    }
    return formatAmount(component.amountPer100g, component.unit, precision);
}

QString valueExplanation(const FoodComponent &component) {
    const auto &marker = component.valueMarker;
    if (marker == "TR") return QStringLiteral("Spuren");
    if (marker == "<LOD") return QStringLiteral("Unter der Nachweisgrenze");
    if (marker == "<LOQ") return QStringLiteral("Unter der Bestimmungsgrenze");
    if (marker == "<LOD or <LOQ") return QStringLiteral("Unter der Nachweis- oder Bestimmungsgrenze");
    return QStringLiteral("Kein Mess- oder Zahlenwert angegeben");
}

void addNutrient(QVBoxLayout &layout, const FoodComponent &component) {
    auto *row = new QFrame(layout.parentWidget());
    row->setObjectName("nutritionNutrientRow");
    auto *line = new QHBoxLayout(row);
    const int horizontal = Theme::metric("spaceMd");
    const int vertical = Theme::metric("spaceXs");
    line->setContentsMargins(horizontal, vertical, horizontal, vertical);
    line->setSpacing(horizontal);

    line->addWidget(detailLabel(component.nameDe, row), 1);
    auto *amount = detailLabel(displayValue(component), row);
    amount->setWordWrap(false);
    amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (!component.amountPer100g) {
        amount->setToolTip(valueExplanation(component));
        amount->setAccessibleDescription(valueExplanation(component));
    }
    line->addWidget(amount);
    layout.addWidget(row);
}

QFrame *nutrientGroup(QWidget *parent, const QString &name,
                      const std::vector<const FoodComponent *> &components) {
    auto *card = new QFrame(parent);
    card->setObjectName("nutritionGroup");
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *heading = new QPushButton(name, card);
    heading->setObjectName("nutritionGroupHeading");
    heading->setCheckable(true);
    heading->setChecked(true);
    heading->setIcon(heading->style()->standardIcon(QStyle::SP_ArrowDown));
    layout->addWidget(heading);

    auto *body = new QWidget(card);
    auto *rows = new QVBoxLayout(body);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(0);
    for (const auto *component : components) {
        addNutrient(*rows, *component);
    }
    layout->addWidget(body);
    QObject::connect(heading, &QPushButton::toggled, body, [heading, body](const bool expanded) {
        heading->setIcon(heading->style()->standardIcon(expanded ? QStyle::SP_ArrowDown : QStyle::SP_ArrowRight));
        body->setVisible(expanded);
    });
    return card;
}

void addOverview(QVBoxLayout &layout, const FoodDetails &food) {
    const struct {
        const char *code;
        const char *label;
        bool followedBySeparator = false;
    } metrics[] = {
        {"ENERCC", "Energie", true},
        {"PROT625", "Protein"},
        {"FAT", "Fett"},
        {"CHO", "Kohlenhydrate"},
        {"FIBT", "Ballaststoffe"},
    };

    auto *overview = new QWidget(layout.parentWidget());
    overview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    auto *row = new QHBoxLayout(overview);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(Theme::metric("spaceSm"));
    auto captionFont = overview->font();
    captionFont.setPixelSize(Theme::metric("fontCaption"));
    const int columnWidth = QFontMetrics(captionFont).horizontalAdvance(QStringLiteral("Kohlenhydrate"))
        + Theme::metric("spaceXs");

    for (const auto &[code, label, followedBySeparator] : metrics) {
        const auto component = std::ranges::find_if(food.components, [code](const auto &entry) {
            return entry.code == QLatin1String(code);
        });
        auto *column = new QWidget(overview);
        column->setMinimumWidth(columnWidth);
        column->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);
        auto *texts = new QVBoxLayout(column);
        texts->setContentsMargins(0, 0, 0, 0);
        texts->setSpacing(Theme::metric("spaceTight"));

        auto *value = detailLabel(component == food.components.end() ?
            QStringLiteral("–") : displayValue(*component, 4), column);
        value->setObjectName("nutritionSummaryValue");
        value->setAlignment(Qt::AlignCenter);
        if (component != food.components.end() && !component->amountPer100g) {
            value->setToolTip(valueExplanation(*component));
        }
        texts->addWidget(value);

        auto *caption = detailLabel(QString::fromLatin1(label), column);
        caption->setObjectName("nutritionSummaryCaption");
        caption->setAlignment(Qt::AlignCenter);
        texts->addWidget(caption);

        row->addWidget(column, 1, Qt::AlignVCenter);
        if (followedBySeparator) {
            auto *separator = new QFrame(overview);
            separator->setObjectName("nutritionSummarySeparator");
            separator->setFixedSize(Theme::metric("borderWidth"), Theme::metric("spaceXl"));
            row->addWidget(separator, 0, Qt::AlignVCenter);
        }
    }
    layout.addWidget(overview);
}
}

NutritionView::NutritionView(ApiClient &apiClient, QWidget *parent) : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    splitter = new WorkspaceSplitter(Qt::Horizontal, this);
    layout->addWidget(splitter, 1);
    auto *catalog = new QWidget(splitter);
    auto *catalogLayout = new QVBoxLayout(catalog);
    catalogLayout->setContentsMargins(0, 0, 0, 0);
    catalogLayout->setSpacing(0);

    auto *toolbar = new QHBoxLayout;
    const int horizontal = Theme::metric("spaceXl");
    const int vertical = Theme::metric("spaceSm");
    toolbar->setContentsMargins(horizontal, vertical, horizontal, vertical);
    toolbar->setSpacing(vertical);
    catalogLayout->addLayout(toolbar);
    search = addSearchField(*toolbar, "Lebensmittel suchen");

    count = new QLabel(catalog);
    count->setContentsMargins(horizontal, 0, horizontal, vertical);
    catalogLayout->addWidget(count);

    list = new QListWidget(catalog);
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setMouseTracking(true);
    list->viewport()->setAttribute(Qt::WA_Hover);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setItemDelegate(new FoodDelegate(list));
    catalogLayout->addWidget(list, 1);
    splitter->addWidget(catalog);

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
            const auto macros = QStringLiteral("%1 · Protein %2 · Fett %3 · Kohlenhydrate %4")
                .arg(formatAmount(food.kilocalories, "kcal", 4), formatAmount(food.protein, "g", 4),
                     formatAmount(food.fat, "g", 4), formatAmount(food.carbohydrates, "g", 4));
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
    content->setObjectName("nutritionDetailContent");
    content->setAttribute(Qt::WA_StyledBackground);
    content->setStyleSheet(Theme::style(Theme::nutritionDetail));
    auto *layout = new QVBoxLayout(content);
    const int inset = Theme::metric("spaceLg");
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->setSizeConstraint(QLayout::SetMinimumSize);

    auto *header = new QFrame(content);
    header->setObjectName("nutritionHeader");
    header->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto *heading = new QVBoxLayout(header);
    heading->setContentsMargins(inset, inset, inset, inset);
    heading->setSpacing(Theme::metric("spaceXs"));
    auto *title = detailLabel(food.nameDe, header);
    title->setObjectName("nutritionTitle");
    heading->addWidget(title);
    if (!food.note.isEmpty()) {
        heading->addWidget(detailLabel(food.note, header));
    }
    layout->addWidget(header);

    auto *body = new QWidget(content);
    auto *bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(inset, inset, inset, inset);
    bodyLayout->setSpacing(Theme::metric("spaceMd"));
    addOverview(*bodyLayout, food);

    QMap<QString, std::vector<const FoodComponent *>> groups;
    for (const auto &component : food.components) {
        for (const auto &membership : component.groups) {
            groups[membership.nameDe].push_back(&component);
        }
    }
    for (auto group = groups.cbegin(); group != groups.cend(); ++group) {
        bodyLayout->addWidget(nutrientGroup(body, group.key(), group.value()));
    }
    bodyLayout->addStretch(1);
    layout->addWidget(body, 1);
    detail->setWidget(content);
}
