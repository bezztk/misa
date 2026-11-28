#include "WorkspaceSplitter.h"
#include "Theme.h"

WorkspaceSplitter::WorkspaceSplitter(
    const Qt::Orientation orientation,
    QWidget *parent
) : QSplitter(orientation, parent) {
    setChildrenCollapsible(false);
    setHandleWidth(Theme::metric("borderWidth"));
    setStyleSheet(Theme::style(Theme::splitter));
}
