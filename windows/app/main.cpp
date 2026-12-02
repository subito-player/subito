#include "appinfo.h"
#include "appmodel.h"
#include "checkcommand.h"
#include "controlwindow.h"
#include "displays.h"
#include "drill.h"
#include "drillwindow.h"
#include "engine/engine.h"
#include "engine/outputwindow.h"
#include "engine/renderhub.h"
#include "headless.h"
#include "launcharguments.h"
#include "log.h"
#include "options.h"
#include "platform/platform.h"
#include "preflightrunner.h"
#include "settings.h"
#include "statefile.h"
#include "strings.h"

#include <QApplication>
#include <QSessionManager>
#include <QSysInfo>
#include <QTimer>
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
    StateFile stateFile(settings.file(StateFile::fileName));
    const std::optional<QString> argument = LaunchArguments::showPath(QCoreApplication::arguments().mid(1));
    // Read before the model writes cleanExit = false over it.
    const std::optional<RecoveryState> saved = stateFile.load();
    const LaunchPlan plan =
        Recovery::plan(saved, argument ? std::optional(StateFile::showPath(*argument)) : std::nullopt);
    logLine("launch plan " + StateFile::describe(plan));
    // Filled once the control window exists; declared first, so the window and its previews go before them.
    std::unique_ptr<RenderHub> hub;
    std::unique_ptr<Engine> engine;
    std::unique_ptr<OutputWindow> output;
    NullPlayer null;
    AppModel model(&null, &settings);
    DisplayWatcher watcher(nullptr, nullptr, options.style, &settings);
    // The mode outlives a clean quit too; only a crash recovery also brings back the live cue.
    model.restoreMode(saved ? saved->mode : Mode::rehearsal);
    PreflightRunner preflight(
        [](const QString &file, const std::atomic<bool> *stop) { return Probe::clip(file, stop); },
        [&watcher](const std::optional<OutputStatus> &output) {
            return Probe::system(output, watcher.outputScreen());
        });
    model.setPreflight(&preflight);
    model.setStateFile(&stateFile);
    ControlWindow window(&model, &watcher);

    hub = std::make_unique<RenderHub>();
    QString error;
    if (hub->start(&error)) {
        logLine("graphics: " + hub->glInfo());
        engine = std::make_unique<Engine>(hub.get(), options.mpv, Platform::logsFolder() + "/mpv-");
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
    QObject::connect(&model, &AppModel::presentationChanged, &model, [&](OutputPresentation presentation) {
        if (output)
            output->present(presentation, watcher.controlScreen());
        watcher.setPlacing(presentation == OutputPresentation::fullscreen);
        if (presentation != OutputPresentation::fullscreen)
            Platform::releaseCursor();
    });
    Platform::watchSystem([&model] { model.setAudioDevice(Platform::audioDevice()); });
#if QT_CONFIG(sessionmanager)
    // Windows shows the shutdown reason; only the operator's own presses ever quit.
    QObject::connect(qApp, &QGuiApplication::commitDataRequest, &model, [&model](QSessionManager &manager) {
        if (!model.allowsSessionEnd())
            manager.cancel();
    });
#endif

    watcher.reattach();
    model.launch(plan, Recovery::recoveries(plan, saved));
    model.start();
    window.start();
    // Once per launch, after the show is up; checkForUpdates refuses it in concert.
    QTimer::singleShot(5000, &model, &AppModel::checkForUpdates);
    const int code = QCoreApplication::exec();
    // A confirmed quit marks the state clean, so the next launch opens the last show.
    if (model.quitConfirmed())
        model.saveState(true);
    return code;
}

// Any `--` option but the drill's goes to CheckCommand, as on the Mac: --check, --mcp, else usage.
bool headless(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (std::strncmp(argv[i], "--", 2) == 0)
            return true;
    }
    return false;
}

int runHeadless(int argc, char *argv[])
{
    Platform::consoleOutput();
    // Not a QApplication: no window or display; Qt still finds its image plugins and reads the arguments as UTF-16.
    QCoreApplication app(argc, argv);
    // libmpv refuses any other numeric locale.
    std::setlocale(LC_NUMERIC, "C");
    const CheckCommand command = CheckCommand::parse(QCoreApplication::arguments().mid(1));
    switch (command.kind) {
    case CheckCommand::Kind::check:
        return Check::run(command.path);
    case CheckCommand::Kind::mcp:
        return Mcp::run();
    case CheckCommand::Kind::usage:
    case CheckCommand::Kind::app:
        break;
    }
    std::fputs(CheckCommand::usage(AppInfo::name).toUtf8().constData(), stderr);
    return CheckCommand::usageExitCode;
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
        Platform::consoleOutput();
        std::printf("%s %s\n", AppInfo::name, AppInfo::version);
        return 0;
    }
    if (drill && list) {
        Platform::consoleOutput();
        std::fputs(Drill::list().toUtf8().constData(), stdout);
        return 0;
    }
    // Also before the instance check: --check and --mcp run beside a running app and never touch its files.
    if (!drill && headless(argc, argv))
        return runHeadless(argc, argv);
    // Before any window, settings file or log line: the running one keeps the show, and its log is its own.
    if (!Platform::claimInstance(AppInfo::bundleId)) {
        // Started from cmd, the lines reach it; nothing here may touch the running instance's log.
        Platform::consoleOutput();
        QString found;
        if (Platform::raiseRunningInstance(&found)) {
            std::printf("%s is already running, brought it to the front\n", AppInfo::name);
            if (!found.isEmpty())
                std::fprintf(stderr, "control window: found %s\n", found.toUtf8().constData());
        } else {
            std::printf("%s is already running, but its window was not found\n", AppInfo::name);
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

    // The drill's log stays next to the exe, where hardware run 1 collects it.
    const QString logPath = folder + '/' + AppInfo::name + ".log";
    const bool logging = drill ? openLog(logPath) : openLogFolder(Platform::logsFolder());
    Platform::startProcess();
    Platform::guardSystemMenu();
    qInstallMessageHandler(logQtMessage);
    logLine(QString("start: %1 %2%3, Qt %4, libmpv client API %5.%6, %7")
                .arg(AppInfo::name, AppInfo::version, drill ? " --drill" : "")
                .arg(qVersion())
                .arg(mpv_client_api_version() >> 16)
                .arg(mpv_client_api_version() & 0xffff)
                .arg(QSysInfo::prettyProductName()));
    if (!drill) {
        if (const int pruned = Logs::prune(Platform::logsFolder(), QDateTime::currentDateTime()))
            logLine(QString("logs: %1 files older than %2 days removed").arg(pruned).arg(Logs::keepDays));
    }
    for (const QString &line : options.taken)
        logLine("options.txt: " + line);
    for (const QString &warning : options.warnings)
        logLine("warning: " + warning);

    const int code = drill ? runDrill(options, logging ? logPath : QString()) : runShow(options);
    Platform::releaseCursor();
    logLine("quit");
    return code;
}
