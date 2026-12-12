#include "NutritionView.h"

#include "ListUi.h"
#include "Theme.h"
#include "UiLocale.h"
#include "../api/ApiClient.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace {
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
            index.data(Qt::UserRole).toString(), Qt::ElideRight, line.width()
        );
        painter->drawText(line, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, macros);
        painter->restore();
    }
};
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
    toolbar->addWidget(new QLabel("Je 100 g essbarer Anteil", this));

    status = new QLabel(this);
    status->setContentsMargins(horizontal, vertical, horizontal, vertical);
    status->hide();
    layout->addWidget(status);

    list = new QListWidget(this);
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(Theme::style(Theme::flatList));
    list->setSelectionMode(QAbstractItemView::NoSelection);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setItemDelegate(new FoodDelegate(list));
    layout->addWidget(list, 1);

    connect(search, &QLineEdit::textChanged, this, &NutritionView::loadFoods);
    loadFoods();
}

void NutritionView::loadFoods() {
    list->clear();
    status->hide();
    apiClient.getFoods(search->text().trimmed(), *this, [this, request = ++requestId](auto foods) {
        if (request != requestId) {
            return;
        }
        if (!foods || foods->empty()) {
            status->setText(foods ? "Keine Lebensmittel gefunden." : "Lebensmittel konnten nicht geladen werden.");
            status->show();
            return;
        }

        for (const auto &food : *foods) {
            const auto macros = QStringLiteral("Protein %1 · Fett %2 · Kohlenhydrate %3")
                .arg(grams(food.protein), grams(food.fat), grams(food.carbohydrates));
            auto *item = new QListWidgetItem(food.name, list);
            item->setData(Qt::UserRole, macros);
            item->setData(Qt::AccessibleTextRole, food.name + "\n" + macros);
            item->setToolTip(macros);
        }
    });
}
