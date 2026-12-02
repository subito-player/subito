#include "appinfo.h"
#include "appmodel.h"
#include "headless.h"
#include "log.h"
#include "paths.h"
#include "platform/platform.h"
#include "preflightrunner.h"
#include "statefile.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <atomic>
#include <clocale>

// W4: preflight, crash recovery, logs and the output view.
class TestSafety : public QObject
{
    Q_OBJECT

private slots:
    void stateFileRoundTripsAndAFolderRecoversItsMovie();
    void recoveredLaunchArmsTheLiveClipWhereItWas();
    void mcpRefusesWritesWhileTheRunningAppsShowIsUnknown();
    void logsOlderThanTwoWeeksArePruned();
    void copiedLogsLandInANewFolder();
    void failedLogCopyLeavesNothingBehind();
    void copiedLogsBecomeOneZip();
    void failedZipKeepsTheFolder();
    void hungTarIsStoppedAndLeavesNoZip();
    void containersTheMacCannotPlayAreYellowNotRed();
    void probesAreKeptPerFileAndPendingClipsWait();
    void unansweredProbeIsNotCheckedAndRetried();
    void forgetStopsTheOldShowsProbes();
    void editsAndPictureChangesCheckTheShowAgain();
    void probeReadsTheSampleClips();
    void checkOfTheSamplesMatchesTheMacApp();
    void outputViewNeedsTwoClicksAndConcertIsFullscreen();
    // Last: it points the process's log at a folder of its own.
    void logFolderThatCannotBeWrittenIsRetried();
};

namespace {
// Records what the model asks of the engine; every picture shows.
class FakePlayer : public Player
{
public:
    Effects applied;

    void apply(const Effects &effects) override { applied.insert(applied.end(), effects.begin(), effects.end()); }
    void setPictures(const std::vector<std::optional<LogoFile>> &) override {}
    bool showable(int) const override { return true; }
    std::optional<PlayTime> time(Slot) const override { return PlayTime{0, 60}; }
    QString file(Slot) const override { return {}; }
    void setDefaultBreakTitle(const QString &) override {}
};

QString canonical(const QTemporaryDir &dir)
{
    return QFileInfo(dir.path()).canonicalFilePath();
}

void writeFile(const QString &path, const QByteArray &content)
{
    QDir().mkpath(paths::folder(path));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write(content) == content.size());
}

ClipProbe film(bool exists = true)
{
    ClipProbe probe;
    probe.exists = probe.playable = probe.hasVideo = exists;
    probe.width = 1920;
    probe.height = 1080;
    probe.fps = 24000.0 / 1001;
    probe.duration = 60;
    return probe;
}

const auto noPicture = [](int) { return false; };
const auto noSystem = [](const std::optional<OutputStatus> &) { return SystemProbe{}; };

Cue clipCue(const QString &url)
{
    Cue cue;
    cue.kind = Cue::Kind::clip;
    cue.clip.file = paths::fileName(url);
    cue.url = url;
    return cue;
}
} // namespace

// The clean quit's snapshot is the one on disk, however many came before; a folder argument names its movie file.
void TestSafety::stateFileRoundTripsAndAFolderRecoversItsMovie()
{
    QTemporaryDir dir;
    const QString root = canonical(dir);
    writeFile(root + "/Gala/Gala.movie.json", R"({"format": 1, "title": "Gala", "items": []})");
    RecoveryState crashed;
    crashed.showPath = root + "/Gala/Gala.movie.json";
    crashed.mode = Mode::concert;
    crashed.liveIndex = 3;
    crashed.livePosition = 134.5;
    crashed.cover = Cover::logo(2);
    crashed.recoveries = 1;
    crashed.savedAt = QDateTime(QDate(2026, 12, 2), QTime(20, 15, 3), QTimeZone::UTC);
    RecoveryState older = crashed;
    older.liveIndex = 1;
    {
        StateFile file(root + "/settings/" + StateFile::fileName);
        for (int second = 0; second < 500; ++second) {
            older.livePosition = second;
            file.save(older);
        }
        file.saveNow(crashed);
        QCOMPARE(file.load(), std::optional(crashed));
    }
    const std::optional<RecoveryState> saved = StateFile(root + "/settings/" + StateFile::fileName).load();
    QCOMPARE(StateFile::showPath(root + "/Gala/./"), root + "/Gala/Gala.movie.json");
    QCOMPARE(StateFile::showPath(root + "/Other/../Gala/Gala.movie.json"), root + "/Gala/Gala.movie.json");
    const LaunchPlan plan = Recovery::plan(saved, StateFile::showPath(root + "/Gala"));
    QCOMPARE(plan, (LaunchPlan{LaunchPlan::Kind::recover, root + "/Gala/Gala.movie.json", Mode::concert, 3, 134.5}));
}

// Same show and mode, the live clip armed where it was, said until the first GO, which also resets the count.
void TestSafety::recoveredLaunchArmsTheLiveClipWhereItWas()
{
    QTemporaryDir dir;
    const QString root = canonical(dir);
    const QString show = root + "/show.movie.json";
    writeFile(show, R"({"format": 1, "title": "T", "items": [{"type": "clip", "file": "01_a.mp4"},
        {"type": "clip", "file": "02_b.mp4"}, {"type": "clip", "file": "03_c.mp4"}]})");
    Settings settings(root + "/settings");
    StateFile state(settings.file(StateFile::fileName));
    FakePlayer player;
    double now = 0;
    AppModel model(&player, &settings, [&now] { return now; });
    model.setLang(Lang::en);
    model.setStateFile(&state);
    RecoveryState crashed;
    crashed.showPath = show;
    crashed.mode = Mode::concert;
    crashed.liveIndex = 1;
    crashed.livePosition = 74.5;
    const LaunchPlan plan = Recovery::plan(crashed, std::nullopt);
    model.restoreMode(crashed.mode);
    model.launch(plan, Recovery::recoveries(plan, crashed));

    QCOMPARE(model.state().mode(), Mode::concert);
    QCOMPARE(model.state().armedIndex(), std::optional(1));
    QCOMPARE(model.state().armedAt(), 74.5);
    QCOMPARE(model.state().base().kind, Base::Kind::black);
    QCOMPARE(model.status().front().text, QString("Recovered. Was playing 02 at 1:14."));
    // A second crash before any GO recovers the same clip, now counted.
    QTRY_VERIFY(state.load() && state.load()->liveIndex == 1 && state.load()->recoveries == 1);
    QCOMPARE(state.load()->livePosition, std::optional(74.5));

    // Loaded, then parked: GO waits for the second report.
    const QString file = model.state().cues()[1].url;
    model.armedReady(*model.state().armedSlot(), file, 120);
    model.armedReady(*model.state().armedSlot(), file, 120);
    model.send({Command::Kind::go});
    QCOMPARE(model.state().liveIndex(), std::optional(1));
    QVERIFY(!model.recoveryNotice());
    QVERIFY(model.status().front().text != QString("Recovered. Was playing 02 at 1:14."));
    QTRY_VERIFY(state.load() && state.load()->recoveries == 0 && !state.load()->cleanExit);
    model.saveState(true);
    QVERIFY(state.load()->cleanExit);
}

// Writes are refused unless the open show is known: a running app whose state.json cannot be read may have one.
void TestSafety::mcpRefusesWritesWhileTheRunningAppsShowIsUnknown()
{
    QTemporaryDir dir;
    const QString state = dir.filePath(StateFile::fileName);
    const QString show = dir.filePath("gala.movie.json");
    RecoveryState open;
    open.showPath = show;
    open.savedAt = QDateTime::currentDateTimeUtc();
    Recovery::save(open, state);
    QCOMPARE(Mcp::openFiles(false, state), std::optional(QStringList()));
    QCOMPARE(Mcp::openFiles(true, state), std::optional(QStringList{show}));
    QVERIFY(!Mcp::openFiles(std::nullopt, state));
    RecoveryState showless = open;
    showless.showPath.reset();
    Recovery::save(showless, state);
    QCOMPARE(Mcp::openFiles(true, state), std::optional(QStringList()));
    writeFile(state, "{ not json");
    QVERIFY(!Mcp::openFiles(true, state));
    QVERIFY(QFile::remove(state));
    QVERIFY(!Mcp::openFiles(true, state));
    QCOMPARE(Mcp::openFiles(false, state), std::optional(QStringList()));
}

void TestSafety::logsOlderThanTwoWeeksArePruned()
{
    QTemporaryDir dir;
    const QDateTime now(QDate(2026, 12, 2), QTime(12, 0));
    const auto make = [&](const QString &name, int daysOld) {
        writeFile(dir.filePath(name), "x\n");
        QFile file(dir.filePath(name));
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(now.addDays(-daysOld), QFileDevice::FileModificationTime));
    };
    make("2026-11-17.log", 15);
    make("mpv-A.log", 20);
    make("2026-11-19.log", 13);
    make("2026-12-02.log", 0);
    make("notes.txt", 30);
    QCOMPARE(Logs::prune(dir.path(), now), 2);
    QStringList left = QDir(dir.path()).entryList(QDir::Files);
    left.sort();
    QCOMPARE(left, (QStringList{"2026-11-19.log", "2026-12-02.log", "notes.txt"}));
}

// "Copy logs to Desktop": a folder of its own each time, every file in it, today's included.
void TestSafety::copiedLogsLandInANewFolder()
{
    QTemporaryDir logs;
    QTemporaryDir desktop;
    writeFile(logs.filePath("2026-12-02.log"), "today\n");
    writeFile(logs.filePath("mpv-A.log"), "mpv\n");
    const QDateTime at(QDate(2026, 12, 2), QTime(21, 5, 9));
    const std::optional<QString> copied = Logs::copy(logs.path(), desktop.path(), at);
    QCOMPARE(copied, std::optional(desktop.path() + '/' + AppInfo::name + " logs 2026-12-02 21-05-09"));
    QStringList files = QDir(*copied).entryList(QDir::Files);
    files.sort();
    QCOMPARE(files, (QStringList{"2026-12-02.log", "mpv-A.log"}));
    QFile today(*copied + "/2026-12-02.log");
    QVERIFY(today.open(QIODevice::ReadOnly));
    QCOMPARE(today.readAll(), QByteArray("today\n"));
    // The same second again never mixes two copies.
    QCOMPARE(Logs::copy(logs.path(), desktop.path(), at), std::nullopt);
}

// A file it cannot read stops the copy, and the Desktop keeps no half-filled folder.
void TestSafety::failedLogCopyLeavesNothingBehind()
{
    QTemporaryDir logs;
    QTemporaryDir desktop;
    writeFile(logs.filePath("2026-12-01.log"), "yesterday\n");
    writeFile(logs.filePath("2026-12-02.log"), "today\n");
    QVERIFY(QFile::setPermissions(logs.filePath("2026-12-02.log"), QFileDevice::Permissions()));
    QVERIFY(!Logs::copy(logs.path(), desktop.path(), QDateTime(QDate(2026, 12, 2), QTime(21, 5, 9))));
    QVERIFY(QDir(desktop.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty());
    QFile::setPermissions(logs.filePath("2026-12-02.log"), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

// Field report: Explorer's zip refused the copied folder under an accented user name; tar makes one zip beside it.
void TestSafety::copiedLogsBecomeOneZip()
{
    QTemporaryDir logs;
    QTemporaryDir home;
    const QString desktop = home.filePath("Árvíztűrő/Asztal");
    QVERIFY(QDir().mkpath(desktop));
    writeFile(logs.filePath("2026-12-02.log"), "today\n");
    writeFile(logs.filePath("mpv-A.log"), "mpv\n");
    const QDateTime at(QDate(2026, 12, 2), QTime(21, 5, 9));
    const std::optional<QString> copied = Logs::copy(logs.path(), desktop, at);
    QVERIFY(copied);
    QCOMPARE(Logs::zipName(at), QString(AppInfo::name) + "-logs-20261202-210509.zip");
    const std::optional<QString> zip = Logs::zip(*copied, Logs::zipName(at), Platform::tarProgram());
    QCOMPARE(zip, std::optional(desktop + '/' + AppInfo::name + "-logs-20261202-210509.zip"));
    QVERIFY(!QFileInfo::exists(*copied));
    QFile file(*zip);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.read(4), QByteArray("PK\x03\x04"));
    QProcess list;
    list.start(Platform::tarProgram(), {"-tf", *zip});
    QVERIFY(list.waitForFinished(10000));
    QStringList entries = QString::fromUtf8(list.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
    entries.sort();
    const QString folder = QFileInfo(*copied).fileName();
    QCOMPARE(entries, (QStringList{folder + '/', folder + "/2026-12-02.log", folder + "/mpv-A.log"}));
}

// No tar, or one that fails: the copied folder stays as the result, and no half-written zip is left.
void TestSafety::failedZipKeepsTheFolder()
{
    QTemporaryDir logs;
    QTemporaryDir desktop;
    writeFile(logs.filePath("2026-12-02.log"), "today\n");
    const QDateTime at(QDate(2026, 12, 2), QTime(21, 5, 9));
    const std::optional<QString> copied = Logs::copy(logs.path(), desktop.path(), at);
    QVERIFY(copied);
    QCOMPARE(Logs::zip(*copied, Logs::zipName(at), desktop.filePath("no-tar")), std::nullopt);
    // The real tar, told to write into a folder that does not exist: it fails on every platform.
    QCOMPARE(Logs::zip(*copied, "missing/" + Logs::zipName(at), Platform::tarProgram()), std::nullopt);
    QVERIFY(QFileInfo::exists(*copied + "/2026-12-02.log"));
    QCOMPARE(QDir(desktop.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot),
             QStringList{QFileInfo(*copied).fileName()});
}

// A tar that never returns is killed after the timeout; the zip it began goes, the folder stays.
void TestSafety::hungTarIsStoppedAndLeavesNoZip()
{
    QTemporaryDir logs;
    QTemporaryDir desktop;
    QTemporaryDir tools;
    writeFile(logs.filePath("2026-12-02.log"), "today\n");
    const QDateTime at(QDate(2026, 12, 2), QTime(21, 5, 9));
    const std::optional<QString> copied = Logs::copy(logs.path(), desktop.path(), at);
    QVERIFY(copied);
    // Writes a few bytes where the zip goes ($4 after -a -c -f), then hangs.
    const QString hung = tools.filePath("tar");
    writeFile(hung, "#!/bin/sh\nprintf PK > \"$4\"\nexec sleep 30\n");
    QVERIFY(QFile::setPermissions(hung, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    QElapsedTimer timer;
    timer.start();
    QCOMPARE(Logs::zip(*copied, Logs::zipName(at), hung, 500), std::nullopt);
    QVERIFY(timer.elapsed() < 10000);
    QVERIFY(!QFileInfo::exists(desktop.filePath(Logs::zipName(at))));
    QVERIFY(QFileInfo::exists(*copied + "/2026-12-02.log"));
}

// The new Windows rule (no Swift oracle): libmpv plays MKV, WebM and AVI, the Mac app does not.
void TestSafety::containersTheMacCannotPlayAreYellowNotRed()
{
    const std::vector<Cue> cues = {clipCue("/show/01_a.mkv"), clipCue("/show/02_b.mp4"), clipCue("/show/03_c.WebM"),
                                   clipCue("/show/04_d.avi")};
    Probes probes = {{cues[0].url, film()}, {cues[1].url, film()}, {cues[2].url, film()}};
    probes[cues[3].url] = film();
    probes[cues[3].url].playable = false;
    const std::vector<Finding> findings = WindowsPreflight::show(cues, {}, probes, {}, {});
    const std::vector<Finding> expected = {
        {Severity::warn, 0, Finding::Kind::windowsOnly, "01_a.mkv"},
        {Severity::warn, 2, Finding::Kind::windowsOnly, "03_c.WebM"},
        {Severity::block, 3, Finding::Kind::notPlayable, "04_d.avi"},
    };
    QCOMPARE(findings.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i)
        QVERIFY2(findings[i] == expected[i], qPrintable(Finding::kindName(findings[i].kind)));
    QCOMPARE(Finding::kindName(Finding::Kind::windowsOnly), QString("windowsOnly"));
}

// An edit or a re-check probes only new files; a new show probes again; a clip still being probed shows nothing.
void TestSafety::probesAreKeptPerFileAndPendingClipsWait()
{
    QStringList probed;
    PreflightRunner runner(
        [&probed](const QString &file, const std::atomic<bool> *) {
            QMetaObject::invokeMethod(qApp, [&probed, file] { probed << paths::fileName(file); });
            return film(!file.endsWith(QLatin1String("missing.mp4")));
        },
        noSystem);
    const std::vector<Cue> cues = {clipCue("/show/01_a.mp4"), clipCue("/show/02_missing.mp4")};
    const auto none = noPicture;
    runner.checkShow(cues, {}, none);
    QVERIFY(runner.checking());
    QVERIFY(runner.showFindings().empty());
    QTRY_VERIFY(!runner.checking());
    QCOMPARE(runner.blockedCues(), (std::set<int>{1}));
    QCOMPARE(runner.duration(cues[0].url), std::optional(60.0));

    runner.checkShow({cues[0], cues[1], clipCue("/show/03_new.mp4")}, {}, none);
    QTRY_VERIFY(!runner.checking());
    probed.sort();
    QCOMPARE(probed, (QStringList{"01_a.mp4", "02_missing.mp4", "03_new.mp4"}));
    runner.forget();
    runner.checkShow(cues, {}, none);
    QTRY_VERIFY(!runner.checking());
    QTRY_COMPARE(probed.size(), 5);
}

// libmpv gave no answer in time: amber "not checked", never a red dot, and probed again at the next check.
void TestSafety::unansweredProbeIsNotCheckedAndRetried()
{
    std::atomic<int> calls{0};
    PreflightRunner runner(
        [&calls](const QString &, const std::atomic<bool> *) -> std::optional<ClipProbe> {
            return ++calls == 1 ? std::nullopt : std::optional(film());
        },
        noSystem);
    const std::vector<Cue> cues = {clipCue("/show/01_slow.mp4")};
    runner.checkShow(cues, {}, noPicture);
    QTRY_VERIFY(!runner.checking());
    QCOMPARE(runner.showFindings().size(), size_t(1));
    QVERIFY(runner.showFindings().front() == (Finding{Severity::warn, 0, Finding::Kind::notChecked, "01_slow.mp4"}));
    QVERIFY(runner.blockedCues().empty());
    runner.checkShow(cues, {}, noPicture);
    QTRY_VERIFY(!runner.checking());
    QCOMPARE(calls.load(), 2);
    QVERIFY(runner.showFindings().empty());
}

// A new show stops the old one's probes instead of waiting out their timeouts; its own probes run.
void TestSafety::forgetStopsTheOldShowsProbes()
{
    std::atomic<bool> started{false};
    std::atomic<bool> stopped{false};
    PreflightRunner runner(
        [&](const QString &file, const std::atomic<bool> *stop) -> std::optional<ClipProbe> {
            if (!file.endsWith(QLatin1String("stuck.mp4")))
                return film();
            started = true;
            QElapsedTimer timer;
            timer.start();
            while (!*stop && timer.elapsed() < 5000)
                QThread::msleep(5);
            stopped = stop->load();
            return std::nullopt;
        },
        noSystem);
    runner.checkShow({clipCue("/old/01_stuck.mp4")}, {}, noPicture);
    QTRY_VERIFY(started);
    runner.forget();
    QTRY_VERIFY_WITH_TIMEOUT(stopped, 1000);
    runner.checkShow({clipCue("/new/01_a.mp4")}, {}, noPicture);
    QTRY_VERIFY(!runner.checking());
    QVERIFY(runner.showFindings().empty());
}

// An edit probes the clips it adds, a picture change its file again, so the red dots follow the editor.
void TestSafety::editsAndPictureChangesCheckTheShowAgain()
{
    QTemporaryDir dir;
    const QString root = canonical(dir);
    const QString show = root + "/show.movie.json";
    writeFile(show, R"({"format": 1, "title": "T", "items": [{"type": "clip", "file": "01_a.mp4"}]})");
    Settings settings(root + "/settings");
    FakePlayer player;
    AppModel model(&player, &settings, [] { return 0.0; });
    QStringList probed;
    PreflightRunner runner(
        [&probed](const QString &file, const std::atomic<bool> *) -> std::optional<ClipProbe> {
            QMetaObject::invokeMethod(qApp, [&probed, file] { probed << paths::fileName(file); });
            return film(!file.endsWith(QLatin1String("missing.mp4")));
        },
        noSystem);
    model.setPreflight(&runner);
    QVERIFY(model.open(show));
    QTRY_VERIFY(!runner.checking());
    QVERIFY(model.blockedCues().empty());

    model.editor().addClips({root + "/02_missing.mp4"});
    QTRY_VERIFY(!runner.checking());
    QCOMPARE(model.blockedCues(), (std::set<int>{1}));
    const SlotOverride loop = SlotOverride::own({"Loop", root + "/loop.mp4"});
    model.editor().setDefaultPicture(3, loop);
    QTRY_VERIFY(!runner.checking());
    model.editor().setDefaultPicture(3, loop);
    QTRY_VERIFY(!runner.checking());
    QTRY_COMPARE(probed, (QStringList{"01_a.mp4", "02_missing.mp4", "loop.mp4", "loop.mp4"}));
}

// What AVFoundation reads on the Mac, here from libmpv with no picture or sound out, read when the file has loaded.
void TestSafety::probeReadsTheSampleClips()
{
    const QString samples = SUBITO_SAMPLES;
    const ClipProbe title = Probe::clip(samples + "/clips/00_title.mp4").value_or(ClipProbe());
    QVERIFY(title.exists && title.playable && title.hasVideo && title.hasAudio);
    QCOMPARE(QSize(title.width, title.height), QSize(1920, 1080));
    QVERIFY2(qAbs(title.fps - 24000.0 / 1001) < 0.001, qPrintable(QString::number(title.fps)));
    QVERIFY2(qAbs(title.duration - 15) < 0.1, qPrintable(QString::number(title.duration)));
    QCOMPARE(title.codec, QString("h264"));

    const ClipProbe other = Probe::clip(samples + "/clips/03_other_source.mp4").value_or(ClipProbe());
    QVERIFY(other.exists && other.playable && other.hasVideo && other.hasAudio);
    QCOMPARE(QSize(other.width, other.height), QSize(1280, 720));
    QCOMPARE(other.fps, 25.0);
    QCOMPARE(other.codec, QString("h264"));

    const ClipProbe loop = Probe::clip(samples + "/logos/event_loop.mp4").value_or(ClipProbe());
    QVERIFY(loop.playable && loop.hasVideo && !loop.hasAudio);
    QCOMPARE(QSize(loop.width, loop.height), QSize(1920, 1080));
    QCOMPARE(loop.fps, 30.0);
    QCOMPARE(loop.codec, QString("h264"));
    QVERIFY2(qAbs(loop.duration - 4) < 0.1, qPrintable(QString::number(loop.duration)));

    // No answer in time, or stopped: not checked, which is no verdict at all.
    QVERIFY(!Probe::clip(samples + "/clips/00_title.mp4", nullptr, 0));
    const std::atomic<bool> stop{true};
    QVERIFY(!Probe::clip(samples + "/clips/00_title.mp4", &stop));

    QTemporaryDir dir;
    writeFile(dir.filePath("01_text.mp4"), "not a video\n");
    const std::optional<ClipProbe> text = Probe::clip(dir.filePath("01_text.mp4"));
    QVERIFY(text && text->exists && !text->playable);
    const std::optional<ClipProbe> missing = Probe::clip(dir.filePath("02_missing.mp4"));
    QVERIFY(missing && !missing->exists);
    QVERIFY(Probe::image(samples + "/logos/orchestra.png"));
    QVERIFY(!Probe::image(dir.filePath("01_text.mp4")));
}

// samples-check.json: the Mac app's `make check` of these samples, as exit code and finding kinds per cue.
void TestSafety::checkOfTheSamplesMatchesTheMacApp()
{
    QFile reference(QString(SUBITO_TESTS) + "/samples-check.json");
    QVERIFY(reference.open(QIODevice::ReadOnly));
    const QJsonObject mac = QJsonDocument::fromJson(reference.readAll()).object();
    QProcess app;
    app.start(SUBITO_APP, {"--check", QString(SUBITO_SAMPLES) + "/samples.concert.json"});
    QVERIFY(app.waitForFinished(60000));
    QCOMPARE(app.exitStatus(), QProcess::NormalExit);
    QCOMPARE(app.exitCode(), mac["exitCode"].toInt());
    QJsonArray kinds;
    for (const QJsonValue &finding :
         QJsonDocument::fromJson(app.readAllStandardOutput()).object()["findings"].toArray()) {
        if (!finding["cue"].isNull())
            kinds.append(QJsonArray{finding["cue"], finding["kind"]});
    }
    QCOMPARE(kinds, mac["cueKinds"].toArray());
}

// Window and Off are rehearsal debugging: two clicks, never in concert, and concert puts the picture back.
void TestSafety::outputViewNeedsTwoClicksAndConcertIsFullscreen()
{
    QTemporaryDir dir;
    Settings settings(dir.path());
    FakePlayer player;
    double now = 0;
    AppModel model(&player, &settings, [&now] { return now; });
    QSignalSpy shown(&model, &AppModel::presentationChanged);
    model.pickPresentation(OutputPresentation::window);
    QCOMPARE(model.presentation(), OutputPresentation::fullscreen);
    QVERIFY(model.banner() && model.banner()->kind == Banner::Kind::confirmPresentation);
    now = 1;
    model.pickPresentation(OutputPresentation::window);
    QCOMPARE(model.effectivePresentation(), OutputPresentation::window);
    QCOMPARE(shown.size(), 1);
    QCOMPARE(shown.at(0).at(0).value<OutputPresentation>(), OutputPresentation::window);

    // A click on the other view after the confirm window is a first click again.
    model.pickPresentation(OutputPresentation::off);
    now = 10;
    model.pickPresentation(OutputPresentation::off);
    QCOMPARE(model.presentation(), OutputPresentation::window);

    model.requestMode(Mode::concert);
    model.requestMode(Mode::concert);
    QCOMPARE(model.state().mode(), Mode::concert);
    QCOMPARE(model.effectivePresentation(), OutputPresentation::fullscreen);
    QCOMPARE(shown.size(), 2);
    QCOMPARE(shown.at(1).at(0).value<OutputPresentation>(), OutputPresentation::fullscreen);
    model.pickPresentation(OutputPresentation::window);
    model.pickPresentation(OutputPresentation::window);
    QCOMPARE(model.effectivePresentation(), OutputPresentation::fullscreen);
    QVERIFY(!model.banner() || model.banner()->kind != Banner::Kind::confirmPresentation);
}

// A log folder that cannot be made is noted once and tried again a few seconds later, never on every line.
void TestSafety::logFolderThatCannotBeWrittenIsRetried()
{
    QTemporaryDir dir;
    writeFile(dir.filePath("blocked"), "a file where the folder should be\n");
    const QString folder = dir.filePath("blocked/Logs");
    const QString today = folder + '/' + QDate::currentDate().toString(Qt::ISODate) + ".log";
    QVERIFY(!openLogFolder(folder));
    QCOMPARE(logFailure(), std::optional(today));
    QVERIFY(QFile::remove(dir.filePath("blocked")));
    logLine("lost");
    QVERIFY(!QFileInfo::exists(today));
    QTest::qWait(Logs::retrySeconds * 1000 + 200);
    logLine("back");
    QVERIFY(!logFailure());
    QFile file(today);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll().endsWith("back\n"));
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    // libmpv refuses any other numeric locale.
    std::setlocale(LC_NUMERIC, "C");
    TestSafety test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_safety.moc"
