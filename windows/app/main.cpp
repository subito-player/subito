#include "appinfo.h"
#include "controlwindow.h"

#include <QApplication>
#include <cstdio>
#include <cstring>

int main(int argc, char *argv[])
{
    // Before QApplication, so no window or display is ever touched.
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("%s %s\n", AppInfo::name, AppInfo::version);
        return 0;
    }
    QApplication app(argc, argv);
    ControlWindow window;
    window.show();
    return app.exec();
}
