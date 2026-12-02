#include "appinfo.h"
#include "appmodel.h"
#include "controlwindow.h"
#include "displays.h"
#include "drill.h"
#include "drillwindow.h"
#include "engine/engine.h"
#include "engine/outputwindow.h"
#include "engine/renderhub.h"
#include "launcharguments.h"
#include "log.h"
#include "options.h"
#include "platform/platform.h"
#include "settings.h"
#include "strings.h"

#include <QApplication>
#include <QSessionManager>
#include <QSysInfo>
#include <clocale>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mpv/client.h>

namespace {
void logQtMessage(QtMsgType type, const QMessageLogContext &, const QString &message)
{
    static const char *names[] = {"debug", "warning", "critical", "fatal", "info"};
    logLine(QString("qt %1: %2").arg(names[type < 5 ? type : 0], message));
}

// Graphics failed: the control window still runs the show, nothing plays.
class NullPlayer : public Player
{
public:
    void apply(const Effects &) override {}
    void setPictures(const std::vector<std::optional<LogoFile>> &) override {}
    bool showable(int) const override { return false; }
    std::optional<PlayTime> time(Slot) const override { return std::nullopt; }
    QString file(Slot) const override { return {}; }
    void setDefaultBreakTitle(const QString &) override {}
};

int runDrill(const Options &options, const QString &logPath)
{
    QString source = Platform::exeFolder() + "/samples/samples.concert.json";
    for (const QString &argument : QCoreApplication::arguments().mid(1)) {
        if (!argument.startsWith("--"))
            source = argument;
    }
    const DrillShow show = DrillShow::load(source);
    logLine(QString("show: %1 clips from %2").arg(show.clips.size()).arg(source));
    if (!show.problem.isEmpty())
        logLine(show.problem);
    DrillWindow window(options, show, true, logPath);
    window.start();
    return QCoreApplication::exec();
}

int runShow(const Options &options)
{
    Settings settings(Platform::settingsFolder());
    Strings::setEnglish(settings.lang() == Lang::en);
    // Filled once the control window exists; declared first, so the window and its previews go before them.
    std::unique_ptr<RenderHub> hub;
    std::unique_ptr<Engine> engine;
    std::unique_ptr<OutputWindow> output;
    NullPlayer null;
    AppModel model(&null, &settings);
    DisplayWatcher watcher(nullptr, nullptr, options.style, &settings);
    ControlWindow window(&model, &watcher);

    hub = std::make_unique<RenderHub>();
    QString error;
    if (hub->start(&error)) {
        logLine("graphics: " + hub->glInfo());
        engine =
            std::make_unique<Engine>(hub.get(), options.mpv, Platform::exeFolder() + '/' + AppInfo::name + "-mpv-");
        if (!engine->start(&error))
            engine.reset();
    }
    if (engine) {
        output = std::make_unique<OutputWindow>(engine->compositor());
        model.setPlayer(engine.get());
        watcher.setOutput(output.get(), hub.get());
        window.attachEngine(engine.get(), output.get());
        QObject::connect(engine.get(), &Engine::armedReady, &model, &AppModel::armedReady);
        QObject::connect(engine.get(), &Engine::liveEnded, &model, &AppModel::liveEnded);
        QObject::connect(engine.get(), &Engine::loadError, &model,
                         [&model](Slot, const QString &file, LoadFailure failure) { model.loadFailed(file, failure); });
        QObject::connect(engine.get(), &Engine::loopFailed, &model, &AppModel::loopFailed);
    } else {
        logLine("graphics failed, no output: " + error);
        model.graphicsFailed(error);
    }
    QObject::connect(&watcher, &DisplayWatcher::changed, &model, [&] {
        model.outputChanged(watcher.status(), watcher.choices(), watcher.outputId());
        if (window.isVisible())
            window.place();
    });
    QObject::connect(&model, &AppModel::outputPicked, &watcher, &DisplayWatcher::reattach);
#if QT_CONFIG(sessionmanager)
    // Windows shows the shutdown reason; only the operator's own presses ever quit.
    QObject::connect(qApp, &QGuiApplication::commitDataRequest, &model, [&model](QSessionManager &manager) {
        if (!model.allowsSessionEnd())
            manager.cancel();
    });
#endif

    watcher.reattach();
    if (const std::optional<QString> path = LaunchArguments::showPath(QCoreApplication::arguments().mid(1)))
        model.open(*path);
    model.start();
    window.start();
    return QCoreApplication::exec();
}
} // namespace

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
    // Before any window, settings file or log line: the running one keeps the show.
    if (!Platform::claimInstance(AppInfo::bundleId)) {
        if (Platform::raiseRunningInstance()) {
            std::printf("%s is already running, brought it to the front\n", AppInfo::name);
        } else {
            std::printf("%s is already running, but its window was not found\n", AppInfo::name);
            if (openLog(Platform::exeFolder() + '/' + AppInfo::name + ".log"))
                logLine("second launch: the running instance's control window was not found within 2 s");
        }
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
    if (drill)
        Strings::setEnglish(options.english);
    options.checkMpv();

    const QString logPath = folder + '/' + AppInfo::name + ".log";
    const bool logging = openLog(logPath);
    Platform::startProcess();
    Platform::guardSystemMenu();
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

    const int code = drill ? runDrill(options, logging ? logPath : QString()) : runShow(options);
    Platform::releaseCursor();
    logLine("quit");
    return code;
}
