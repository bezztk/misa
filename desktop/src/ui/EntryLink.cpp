#include "EntryLink.h"

#include "Theme.h"

#include <QContextMenuEvent>
#include <QDialog>
#include <QKeyEvent>
#include <QPointer>
#include <QStyleOptionButton>
#include <QStylePainter>

EntryLink::EntryLink(const QIcon &icon, const QString &title, const Presentation presentation, QWidget *parent)
    : QPushButton(icon, QString(), parent) {
    const bool chip = presentation == Presentation::Chip;
    const bool compact = presentation == Presentation::Compact || chip;
    setLinkTitle(title);
    setIconSize(Theme::iconSize(compact ? "iconTiny" : "iconStandard"));
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAutoDefault(false);
    setSizePolicy(compact ? QSizePolicy::Preferred : QSizePolicy::Ignored, QSizePolicy::Fixed);
    if (!compact) {
        setFixedHeight(36);
        setProperty("entryLinkRow", true);
    }
    if (presentation == Presentation::IndentedRow) {
        setProperty("entryLinkIndented", true);
    }
    if (chip) {
        setProperty("entryLinkChip", true);
    }
    static const QString linkStyle = Theme::style(R"(
        QPushButton {
            padding: 0 ${spaceXs}px;
            background: transparent;
            color: ${accent};
            border: ${borderWidth}px solid transparent;
            text-align: left;
            text-decoration: underline;
        }
        QPushButton[entryLinkChip="true"] {
            background: ${surfaceInput};
            border-color: ${borderSubtle};
            border-radius: ${radiusMd}px;
            text-decoration: none;
        }
        QPushButton:hover { background: ${stateHover}; }
        QPushButton:pressed { background: ${statePressed}; }
        QPushButton:focus { border-color: ${borderFocus}; }
        QPushButton[entryLinkRow="true"] {
            padding: 0 ${spaceSm}px;
            font-size: ${fontBody}px;
        }
        QPushButton[entryLinkIndented="true"] { padding-left: 48px; }
    )");
    setStyleSheet(linkStyle);
}

void EntryLink::setLinkTitle(const QString &title) {
    this->title = title;
    setText(QString(title).replace('&', "&&"));
    setAccessibleName(title);
    setToolTip(QStringLiteral("<qt>%1</qt>").arg(title.toHtmlEscaped()));
}

QSize EntryLink::minimumSizeHint() const {
    const int border = Theme::metric("borderWidth");
    const int inset = Theme::metric("spaceXs");
    const int height = qMax(fontMetrics().height(), iconSize().height()) + 2 * border;
    return {iconSize().width() + 2 * (inset + border), qMax(height, minimumHeight())};
}

QSize EntryLink::sizeHint() const {
    QSize size = minimumSizeHint();
    size.rwidth() += Theme::metric("spaceXs") + fontMetrics().horizontalAdvance(title);
    return size;
}

void EntryLink::paintEvent(QPaintEvent *) {
    QStyleOptionButton option;
    initStyleOption(&option);
    const QRect content = style()->subElementRect(QStyle::SE_PushButtonContents, &option, this);
    const int width = qMax(0, content.width() - option.iconSize.width() - Theme::metric("spaceXs"));
    option.text = option.fontMetrics.elidedText(option.text, Qt::ElideRight, width, Qt::TextShowMnemonic);
    QStylePainter(this).drawControl(QStyle::CE_PushButton, option);
}

void EntryLink::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        event->accept();
        if (!event->isAutoRepeat()) {
            click();
        }
        return;
    }
    QPushButton::keyPressEvent(event);
}

void EntryLink::contextMenuEvent(QContextMenuEvent *event) {
    event->accept();
    const QPoint position = event->reason() == QContextMenuEvent::Keyboard
        ? mapToGlobal(QPoint(0, height())) : event->globalPos();
    emit menuRequested(position);
}

void EntryLink::closeParentDialogs(QWidget *source) {
    QPointer<QWidget> window = source->window();
    while (auto *dialog = qobject_cast<QDialog *>(window.data())) {
        auto *parent = dialog->parentWidget();
        window = parent ? parent->window() : nullptr;
        dialog->accept();
    }
}
