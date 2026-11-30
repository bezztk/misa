#include <QApplication>
#include <QFont>
#include <QIcon>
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
    app.setWindowIcon(QIcon(":/assets/icons/app/misa.png"));

    app.setPalette(Theme::applicationPalette(app.palette()));
    QFont font = app.font();
    font.setFamily(Theme::value("fontFamily"));
    app.setFont(font);

    MainWindow window;
    window.setWindowIcon(app.windowIcon());
    window.show();

    return app.exec();
}
