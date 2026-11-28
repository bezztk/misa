#include <QApplication>
#include <QIcon>
#include <QPalette>
#include "src/ui/ContextMenuStyle.h"
#include "src/ui/MainWindow.h"
#include "src/ui/Theme.h"

#ifdef Q_OS_WIN
#include <shobjidl_core.h>
#endif

int main(int argc, char* argv[]) {
#ifdef Q_OS_WIN
    SetCurrentProcessExplicitAppUserModelID(L"Misa.Desktop");
#endif

    QApplication app(argc, argv);
    QApplication::setApplicationName("misa");
    installWidgetStyle();
    app.setWindowIcon(QIcon(":/assets/icons/misa.png"));

    QPalette palette = app.palette();
    palette.setColor(QPalette::Mid, Theme::color("paletteMidText"));
    app.setPalette(palette);

    MainWindow window;
    window.setWindowIcon(app.windowIcon());
    window.show();

    return app.exec();
}
