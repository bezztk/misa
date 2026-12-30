#include "ContextMenuStyle.h"
#include "Theme.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QMenu>
#include <QPainter>
#include <QProxyStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionComboBox>
#include <QStyleOptionMenuItem>
#include <QStyleOptionSlider>

#ifdef Q_OS_WIN
#include <dwmapi.h>
#endif

namespace {

bool isActionMenu(const QWidget *widget) {
    return qobject_cast<const QMenu *>(widget) != nullptr;
}

bool isViewSelector(const QWidget *widget) {
    return widget && widget->property(viewSelectorProperty).toBool();
}

int viewSelectorArrowWidth() {
    return Theme::metric("iconSmall") + 2 * Theme::metric("spaceXs");
}

const QStyleOptionSlider *verticalScrollBarOption(const QStyle::ComplexControl control,
                                                  const QStyleOptionComplex *option) {
    if (control != QStyle::CC_ScrollBar) {
        return nullptr;
    }
    const auto *scrollBar = qstyleoption_cast<const QStyleOptionSlider *>(option);
    return scrollBar && scrollBar->orientation == Qt::Vertical ? scrollBar : nullptr;
}

class ComboBoxItemDelegate final : public QStyledItemDelegate {
public:
    explicit ComboBoxItemDelegate(QComboBox &combo)
        : QStyledItemDelegate(combo.view()), combo(combo) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const QSize size = QStyledItemDelegate::sizeHint(option, index);
        const bool navigation = isViewSelector(&combo);
        const int inset = Theme::metric(navigation ? "spaceSm" : "spaceMd");
        const int rowHeight = Theme::metric(navigation ? "compactFieldHeight" : "formFieldHeight");
        const QVariant count = index.data(comboBoxCountRole);
        const int countWidth = count.isValid()
            ? option.fontMetrics.horizontalAdvance(count.toString()) + Theme::metric("spaceSm") : 0;
        return {size.width() + 2 * inset + countWidth, qMax(rowHeight, size.height() + inset)};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        QStyleOptionViewItem item(option);
        initStyleOption(&item, index);
        const QRect viewport = combo.view()->viewport()->rect();
        item.rect.setLeft(viewport.left());
        item.rect.setRight(viewport.right());
        item.textElideMode = Qt::ElideRight;
        const bool enabled = item.state.testFlag(QStyle::State_Enabled);
        const bool selected = enabled && item.state.testFlag(QStyle::State_Selected);
        const bool hovered = enabled && item.state.testFlag(QStyle::State_MouseOver);
        const bool current = index.row() == combo.currentIndex();

        painter->fillRect(item.rect, Theme::color(selected ? "stateSelected"
            : current || hovered ? "stateHover" : "surfaceRaised"));

        const auto count = index.data(comboBoxCountRole);
        if (count.isValid() && !selected && !current) {
            painter->fillRect(item.rect, item.backgroundBrush);
        }
        const int inset = Theme::metric(isViewSelector(&combo) ? "spaceSm" : "spaceMd");
        item.rect.adjust(inset, 0, -inset, 0);
        if (count.isValid()) {
            const QString countText = count.toString();
            const int countWidth = item.fontMetrics.horizontalAdvance(countText);
            const QRect countRect(item.rect.right() - countWidth + 1, item.rect.top(),
                                  countWidth, item.rect.height());
            painter->save();
            painter->setFont(item.font);
            painter->setPen(Theme::color(enabled ? "textSecondary" : "textDisabled"));
            painter->drawText(QStyle::visualRect(item.direction, item.rect, countRect),
                              Qt::AlignCenter | Qt::TextSingleLine, countText);
            painter->restore();

            const QRect labelRect = item.rect.adjusted(0, 0, -countWidth - Theme::metric("spaceSm"), 0);
            item.rect = QStyle::visualRect(item.direction, item.rect, labelRect);
        }
        item.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus);
        item.backgroundBrush = Qt::NoBrush;
        item.palette.setColor(QPalette::Text, Theme::color(enabled ? "textPrimary" : "textDisabled"));
        combo.view()->style()->drawControl(QStyle::CE_ItemViewItem, &item, painter, item.widget);
    }

private:
    const QComboBox &combo;
};

class WidgetStyle final : public QProxyStyle {
public:
    using QProxyStyle::QProxyStyle;

    void polish(QWidget *widget) override {
        QProxyStyle::polish(widget);
        if (auto *combo = qobject_cast<QComboBox *>(widget)) {
            QFont font(Theme::value("fontFamily"));
            font.setPixelSize(Theme::metric("fontBody"));
            font.setWeight(Theme::fontWeight("fontWeightMedium"));
            combo->setFont(font);
            combo->setAttribute(Qt::WA_Hover);
            auto *view = combo->view();
            view->setFont(font);
            view->setTextElideMode(Qt::ElideRight);
            view->setStyleSheet(Theme::style(Theme::comboPopup));
#ifdef Q_OS_WIN
            view->window()->installEventFilter(this);
#endif
            if (!dynamic_cast<ComboBoxItemDelegate *>(combo->itemDelegate())) {
                combo->setItemDelegate(new ComboBoxItemDelegate(*combo));
            }
        } else if (isActionMenu(widget)) {
            widget->setWindowFlag(Qt::FramelessWindowHint);
            QFont font(Theme::value("fontFamily"));
            font.setPixelSize(Theme::metric("fontBody"));
            widget->setFont(font);
            widget->setMinimumWidth(Theme::metric("actionMenuWidth"));
        }
    }

    int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override {
        if (isActionMenu(widget)) {
            switch (metric) {
                case PM_MenuPanelWidth: return Theme::metric("borderWidth");
                case PM_MenuHMargin: return 0;
                case PM_MenuVMargin: return Theme::metric("spaceXs");
                case PM_SmallIconSize: return Theme::metric("iconStandard");
                default: break;
            }
        }
        return QProxyStyle::pixelMetric(metric, option, widget);
    }

    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *returnData) const override {
        if (hint == SH_ItemView_ScrollMode) {
            return QAbstractItemView::ScrollPerPixel;
        }
        if (qobject_cast<const QComboBox *>(widget)) {
            switch (hint) {
                case SH_ComboBox_Popup: return false;
                case SH_ComboBox_AllowWheelScrolling: return false;
                case SH_ComboBox_ListMouseTracking: return true;
                case SH_ComboBox_PopupFrameStyle: return QFrame::NoFrame;
                default: break;
            }
        }
        if (isActionMenu(widget)) {
            if (hint == SH_Menu_Scrollable) {
                return true;
            }
            if (hint == SH_Menu_Mask) {
                return false;
            }
        }
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }

    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size,
                           const QWidget *widget) const override {
        if (type == CT_ComboBox) {
            if (isViewSelector(widget)) {
                const int width = size.width() + Theme::metric("spaceSm") + Theme::metric("spaceMd")
                    + viewSelectorArrowWidth();
                return {width, Theme::metric("compactFieldHeight")};
            }
            const int width = size.width() + 2 * Theme::metric("spaceMd")
                + Theme::metric("comboArrowWidth") + 2 * Theme::metric("borderWidth")
                + 2 * Theme::metric("spaceXs");
            return {width,
                    qMax(Theme::metric("formFieldHeight"), size.height() + Theme::metric("spaceLg"))};
        }
        if (isActionMenu(widget)) {
            if (type == CT_Menu) {
                return size;
            }
            if (type == CT_MenuItem) {
                const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
                const int height = item->menuItemType == QStyleOptionMenuItem::Separator
                    ? 2 * Theme::metric("spaceXs") + Theme::metric("borderWidth")
                    : Theme::metric("menuRowHeight");
                // QMenu adds the shortcut column and expands the rows to the menu's minimum width.
                return {1, height};
            }
        }
        return QProxyStyle::sizeFromContents(type, option, size, widget);
    }

    QRect subControlRect(ComplexControl control, const QStyleOptionComplex *option,
                         SubControl subControl, const QWidget *widget) const override {
        if (const auto *scrollBar = verticalScrollBarOption(control, option)) {
            if (subControl == SC_ScrollBarAddLine || subControl == SC_ScrollBarSubLine) {
                return {};
            }
            const QRect groove = QProxyStyle::subControlRect(control, option, SC_ScrollBarGroove, widget);
            const int topInset = groove.top() - scrollBar->rect.top();
            const int bottomInset = scrollBar->rect.bottom() - groove.bottom();

            // Offset the space Qt reserves for the line buttons in its track geometry.
            QStyleOptionSlider fullTrack(*scrollBar);
            fullTrack.rect.adjust(0, 0, 0, topInset + bottomInset);
            return QProxyStyle::subControlRect(control, &fullTrack, subControl, widget).translated(0, -topInset);
        }
        if (control == CC_ComboBox) {
            if (subControl == SC_ComboBoxListBoxPopup) {
                QRect popup = option->rect;
                if (const auto *combo = qobject_cast<const QComboBox *>(widget)) {
                    const auto *view = combo->view();
                    int width = view->sizeHintForColumn(combo->modelColumn())
                        + 2 * Theme::metric("borderWidth");
                    if (combo->count() > combo->maxVisibleItems()) {
                        width += view->style()->pixelMetric(PM_ScrollBarExtent, nullptr, view);
                    }
                    popup.setWidth(qMax(popup.width(), width));
                }
                return visualRect(option->direction, option->rect, popup);
            }
            const bool navigation = isViewSelector(widget);
            const int border = navigation ? 0 : Theme::metric("borderWidth");
            const int comboArrowWidth = navigation ? viewSelectorArrowWidth() : Theme::metric("comboArrowWidth");
            const QRect bounds = option->rect.adjusted(border, border, -border, -border);
            if (subControl == SC_ComboBoxArrow) {
                const QRect arrow(bounds.right() - comboArrowWidth + 1, bounds.top(), comboArrowWidth, bounds.height());
                return visualRect(option->direction, option->rect, arrow);
            }
            if (subControl == SC_ComboBoxEditField) {
                const int inset = Theme::metric(navigation ? "spaceSm" : "spaceMd");
                const int trailingInset = navigation ? 0 : inset;
                const QRect label = bounds.adjusted(inset, 0, -comboArrowWidth - trailingInset, 0);
                return visualRect(option->direction, option->rect, label);
            }
        }
        return QProxyStyle::subControlRect(control, option, subControl, widget);
    }

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                            QPainter *painter, const QWidget *widget) const override {
        if (const auto *scrollBar = verticalScrollBarOption(control, option)) {
            QStyleOptionSlider expanded(*scrollBar);
            expanded.state |= State_MouseOver;
            // Paint at the final hover width without starting the style's transition.
            expanded.styleObject = nullptr;
            expanded.subControls &= ~(SC_ScrollBarAddLine | SC_ScrollBarSubLine);
            QProxyStyle::drawComplexControl(control, &expanded, painter, widget);
            return;
        }
        if (control != CC_ComboBox) {
            QProxyStyle::drawComplexControl(control, option, painter, widget);
            return;
        }

        const bool enabled = option->state.testFlag(State_Enabled);
        const bool open = option->state.testFlag(State_On);
        const bool hovered = enabled && option->state.testFlag(State_MouseOver);
        const bool navigation = isViewSelector(widget);
        const bool focused = enabled && option->state.testFlag(State_HasFocus);
        const bool compact = widget && widget->property(compactComboBoxProperty).toBool();
        const QRect rect = option->rect;
        const QRect arrow = subControlRect(control, option, SC_ComboBoxArrow, widget);
        const int separatorX = option->direction == Qt::RightToLeft ? arrow.right() : arrow.left();

        painter->save();
        if (navigation) {
            if (open || hovered) {
                painter->fillRect(rect, Theme::color(open ? "stateSelected" : "statePressed"));
            }
            if (focused && option->state.testFlag(State_KeyboardFocusChange)) {
                painter->setPen(Theme::color("borderFocus"));
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(rect.adjusted(0, 0, -1, -1));
            }
        } else {
            const char *surface = compact ? "surfaceRaised" : "surfaceInput";
            const QColor background = Theme::color(open ? "stateSelected" : hovered ? "stateHover" : surface);
            const QColor border = Theme::color(enabled && (open || focused) ? "borderFocus"
                : compact ? "borderSubtle" : "borderControl");
            if (widget && widget->property(roundedComboBoxProperty).toBool()) {
                const int stroke = Theme::metric("borderWidth");
                const qreal inset = stroke / 2.0;
                const int radius = Theme::metric("radiusMd");
                painter->setRenderHint(QPainter::Antialiasing);
                painter->setPen(QPen(border, stroke));
                painter->setBrush(background);
                painter->drawRoundedRect(QRectF(rect).adjusted(inset, inset, -inset, -inset), radius, radius);
            } else {
                painter->fillRect(rect, background);
                painter->setPen(border);
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(rect.adjusted(0, 0, -1, -1));
            }
            if (!compact) {
                painter->setPen(Theme::color("borderControl"));
                painter->drawLine(separatorX, arrow.top(), separatorX, arrow.bottom());
            }
        }

        const QPoint center = arrow.center();
        const int direction = open ? -1 : 1;
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(Theme::color(enabled ? "textSecondary" : "textDisabled"),
                            1.5, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        painter->drawPolyline(QPolygonF{center + QPoint(-5, -2 * direction), center + QPoint(0, 3 * direction),
                                       center + QPoint(5, -2 * direction)});
        painter->restore();
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget) const override {
        if (isActionMenu(widget)) {
            if (element == PE_PanelMenu) {
                painter->fillRect(option->rect, Theme::color("surfaceRaised"));
                return;
            }
            if (element == PE_FrameMenu) {
                painter->save();
                painter->setPen(Theme::color("borderControl"));
                painter->setBrush(Qt::NoBrush);
                const int border = Theme::metric("borderWidth");
                painter->drawRect(option->rect.adjusted(0, 0, -border, -border));
                painter->restore();
                return;
            }
        }
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }

    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                     const QWidget *widget) const override {
        if (element == CE_ComboBoxLabel) {
            QStyleOptionComboBox label(*qstyleoption_cast<const QStyleOptionComboBox *>(option));
            const QRect field = subControlRect(CC_ComboBox, &label, SC_ComboBoxEditField, widget);
            const int iconWidth = label.currentIcon.isNull() ? 0 : label.iconSize.width() + 4;
            const int textWidth = qMax(0, field.width() - iconWidth - 4);
            label.currentText = label.fontMetrics.elidedText(label.currentText, Qt::ElideRight, textWidth);
            const auto color = Theme::color(label.state.testFlag(State_Enabled) ? "textPrimary" : "textDisabled");
            label.palette.setColor(QPalette::Text, color);
            label.palette.setColor(QPalette::ButtonText, color);
            QProxyStyle::drawControl(element, &label, painter, widget);
            return;
        }
        if ((element != CE_MenuItem && element != CE_MenuScroller) || !isActionMenu(widget)) {
            QProxyStyle::drawControl(element, option, painter, widget);
            return;
        }

        const auto &item = *qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        const QRect rect = item.rect;
        if (item.menuItemType == QStyleOptionMenuItem::Separator) {
            painter->fillRect(rect.x(), rect.y() + Theme::metric("spaceXs"),
                              rect.width(), Theme::metric("borderWidth"), Theme::color("borderSubtle"));
            return;
        }

        const bool enabled = item.state.testFlag(State_Enabled);
        const bool selected = enabled && item.state.testFlag(State_Selected);
        painter->fillRect(rect, Theme::color(selected ? "stateSelected" : "surfaceRaised"));
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(Theme::color(enabled ? "textSecondary" : "textDisabled"),
                            1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

        if (element == CE_MenuScroller) {
            const QPoint center = rect.center();
            const int direction = item.state.testFlag(State_DownArrow) ? 1 : -1;
            painter->drawPolyline(QPolygonF{center + QPoint(-4, -2 * direction), center + QPoint(0, 2 * direction),
                                           center + QPoint(4, -2 * direction)});
            painter->restore();
            return;
        }

        const int iconSize = Theme::metric("iconStandard");
        const int iconGap = Theme::metric("spaceMd");
        const int sidePadding = Theme::metric("spaceLg") - Theme::metric("borderWidth");
        const QRect iconRect(rect.x() + sidePadding, rect.y() + (rect.height() - iconSize) / 2, iconSize, iconSize);
        if (item.checked) {
            const QPoint origin = iconRect.topLeft();
            painter->drawPolyline(QPolygonF{origin + QPoint(2, 8), origin + QPoint(6, 12), origin + QPoint(14, 4)});
        } else if (!item.icon.isNull()) {
            item.icon.paint(painter, iconRect, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
        }

        QRect labelRect = rect.adjusted(sidePadding + iconSize + iconGap, 0, -sidePadding, 0);
        if (item.menuItemType == QStyleOptionMenuItem::SubMenu) {
            const QPoint tip(labelRect.right() - 4, rect.center().y());
            painter->drawPolyline(QPolygonF{tip + QPoint(-4, -4), tip, tip + QPoint(-4, 4)});
            labelRect.adjust(0, 0, -iconSize, 0);
        }

        painter->setFont(item.font);
        const int textFlags = Qt::AlignVCenter | Qt::TextSingleLine;
        const QStringView text(item.text);
        const qsizetype tab = text.indexOf(u'\t');
        if (tab >= 0) {
            painter->setPen(Theme::color(enabled ? "textSecondary" : "textDisabled"));
            painter->drawText(labelRect, textFlags | Qt::AlignRight, text.sliced(tab + 1).toString());
        }
        if (item.reservedShortcutWidth > 0) {
            labelRect.adjust(0, 0, -item.reservedShortcutWidth - iconGap, 0);
        }

        int mnemonic = Qt::TextShowMnemonic;
        if (!styleHint(SH_UnderlineShortcut, &item, widget, nullptr)) {
            mnemonic |= Qt::TextHideMnemonic;
        }
        const QString label = (tab < 0 ? text : text.first(tab)).toString();
        painter->setPen(Theme::color(enabled ? "textPrimary" : "textDisabled"));
        painter->drawText(labelRect, textFlags | Qt::AlignLeft | mnemonic,
                          item.fontMetrics.elidedText(label, Qt::ElideRight, labelRect.width(), mnemonic));
        painter->restore();
    }

#ifdef Q_OS_WIN
protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Show) {
            const auto *popup = static_cast<QWidget *>(watched);
            constexpr auto corners = DWMWCP_DONOTROUND;
            DwmSetWindowAttribute(reinterpret_cast<HWND>(popup->winId()), DWMWA_WINDOW_CORNER_PREFERENCE,
                                  &corners, sizeof(corners));
        }
        return QProxyStyle::eventFilter(watched, event);
    }
#endif
};

} // namespace

void installWidgetStyle() {
    QApplication::setStyle(new WidgetStyle(QApplication::style()->name()));
}
