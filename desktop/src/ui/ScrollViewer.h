#pragma once

class QApplication;
class QAbstractScrollArea;

namespace ScrollViewer {

void install(QApplication &app);

// A positive wheel and touchpad multiplier. The default is 1.0.
void setScrollIntensity(QAbstractScrollArea &area, double scrollIntensity);

}
