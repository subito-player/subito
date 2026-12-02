#include "appinfo.h"
#include "controlwindow.h"
#include "drill.h"
#include "log.h"
#include "options.h"
#include "platform/platform.h"
#include "showlist.h"
#include "strings.h"

#include <QApplication>
#include <QSysInfo>
#include <clocale>
#include <cstdio>
#include <cstring>
#include <mpv/client.h>

static void logQtMessage(QtMsgType type, const QMessageLogContext &, const QString &message)
{
    static const char *names[] = {"debug", "warning", "critical", "fatal", "info"};
    logLine(QString("qt %1: %2").arg(names[type < 5 ? type : 0], message));
}

int main(int argc, char *argv[])
{
    bool drill = false;
    bool list = false;
    for (int i = 1; i < argc; ++i) {
        drill = drill || std::strcmp(argv[i], "--drill") == 0;
        list = list || std::strcmp(argv[i], "--list") == 0;
    }
    // Before QApplication, so no window or display is ever touched.
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("%s %s\n", AppInfo::name, AppInfo::version);
        return 0;
    }
    if (drill && list) {
        std::fputs(Drill::list().toUtf8().constData(), stdout);
        return 0;
    }
    const QString folder = Platform::exeFolder();
    Options options = Options::read(folder + "/options.txt");
    // The spike's fix for mixed scaling, kept as a switch for hardware run 1.
    if (!options.scaling)
        qputenv("QT_ENABLE_HIGHDPI_SCALING", "0");
    // The output window and both previews draw the same textures, so every context shares them.
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    // libmpv refuses any other numeric locale.
    std::setlocale(LC_NUMERIC, "C");
    Strings::setEnglish(options.english);
    options.checkMpv();

    const QString logPath = folder + '/' + AppInfo::name + ".log";
    const bool logging = openLog(logPath);
    Platform::startProcess();
    qInstallMessageHandler(logQtMessage);
    logLine(QString("start: %1 %2%3, Qt %4, libmpv client API %5.%6, %7")
                .arg(AppInfo::name, AppInfo::version, drill ? " --drill" : "")
                .arg(qVersion())
                .arg(mpv_client_api_version() >> 16)
                .arg(mpv_client_api_version() & 0xffff)
                .arg(QSysInfo::prettyProductName()));
    for (const QString &line : options.taken)
        logLine("options.txt: " + line);
    for (const QString &warning : options.warnings)
        logLine("warning: " + warning);

    QString source = folder + "/samples/samples.concert.json";
    for (const QString &argument : QCoreApplication::arguments().mid(1)) {
        if (!argument.startsWith("--"))
            source = argument;
    }
    const ShowList show = ShowList::load(source);
    logLine(QString("show: %1 clips from %2").arg(show.clips.size()).arg(source));
    if (!show.problem.isEmpty())
        logLine(show.problem);

    ControlWindow window(options, show, drill, logging ? logPath : QString());
    window.start();
    const int code = app.exec();
    Platform::releaseCursor();
    logLine("quit");
    return code;
}
