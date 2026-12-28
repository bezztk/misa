#include <QApplication>
#include <QFont>
#include <QLoggingCategory>
#include "src/ui/ContextMenuStyle.h"
#include "src/ui/DialogUtils.h"
#include "src/ui/MainWindow.h"
#include "src/ui/SmoothScrolling.h"
#include "src/ui/SoundFeedback.h"
#include "src/ui/Theme.h"
#include "src/ui/resources/Icons.h"

#ifdef Q_OS_WIN
#include <shobjidl.h>
#endif

int main(int argc, char* argv[]) {
#ifdef Q_OS_WIN
    SetCurrentProcessExplicitAppUserModelID(L"Misa.Desktop");
#endif

    QApplication app(argc, argv);
    QApplication::setApplicationName("misa");
    QLoggingCategory::setFilterRules("qt.multimedia.ffmpeg.mediadataholder.info=false");
    installWidgetStyle();
    installSmoothScrolling(app);
    SoundFeedback::instance();
    installDialogBackdrop(app);
    app.setWindowIcon(Icons::get(Icons::Misa));

    app.setPalette(Theme::applicationPalette(app.palette()));
    QFont font = app.font();
    font.setFamily(Theme::value("fontFamily"));
    app.setFont(font);

    MainWindow window;
    window.setWindowIcon(app.windowIcon());
    window.show();

    return app.exec();
}
