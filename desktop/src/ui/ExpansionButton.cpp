#include "ExpansionButton.h"

#include "Theme.h"

#include <QPainter>

namespace {

constexpr int arrowSize = 24;

QIcon expansionIcon(const bool expanded, const qreal pixelRatio) {
    const int pixelSize = qRound(arrowSize * pixelRatio);
    QPixmap pixmap(pixelSize, pixelSize);
    pixmap.setDevicePixelRatio(pixelRatio);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Theme::color("textPrimary"), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF points[] = {{5, expanded ? 15.0 : 9.0}, {12, expanded ? 9.0 : 15.0}, {19, expanded ? 15.0 : 9.0}};
    painter.drawPolyline(points, 3);
    painter.end();
    return QIcon(pixmap);
}

}

ExpansionButton::ExpansionButton(const QString &title, const bool expanded, QWidget *parent)
    : QToolButton(parent) {
    const int size = Theme::metric("spaceXl");
    setCheckable(true);
    setChecked(expanded);
    setFixedSize(size, size);
    setIconSize(Theme::iconSize("iconSmall"));
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    static const QString style = Theme::style(R"(
        QToolButton {
            background: transparent;
            border: ${borderWidth}px solid transparent;
            border-radius: 0;
        }
        QToolButton:hover { background: ${stateHover}; }
        QToolButton:focus { border-color: ${borderFocus}; }
    )");
    setStyleSheet(style);

    const auto updateAppearance = [this, title](const bool open) {
        setIcon(expansionIcon(open, devicePixelRatioF()));
        const QString action = open ? "Einklappen" : "Ausklappen";
        setToolTip(action);
        setAccessibleName(title + " " + action.toLower());
    };
    updateAppearance(expanded);
    connect(this, &QToolButton::toggled, this, updateAppearance);
}
