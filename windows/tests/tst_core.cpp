#include "claudesetup.h"
#include "clock.h"
#include "dropkind.h"
#include "mcpserver.h"
#include "showloader.h"
#include "slots.h"
#include "stress.h"

#include <QFileInfo>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <cmath>
#include <filesystem>
#include <limits>
#include <stdexcept>

// Core behaviour the shared vectors cannot carry: Qt's drag formats, randomness, NaN, local time, OS-worded errors,
// the Windows-only forms (the PowerShell command line, the write guard that ignores case, NFC names on disk) and MCP
// hooks that are missing, refuse or throw.
class TestCore : public QObject
{
    Q_OBJECT

private slots:
    void aRowDragIsNeverTakenForExplorerFiles();
    void stressStepsPickTheSixKeysAtHumanIntervals();
    void clockTextOfNoNumberIsZero();
    void aMissingFolderIsNamed();
    void aBrokenSlotsFileIsSetAsideUnderItsLocalTime();
    void theClaudeCodeCommandQuotesThePathForPowerShell();
    void aZipOrTheTempFolderIsATemporaryLocation();
    void theWriteGuardIgnoresCase();
    void aShowIsNeverReplacedWithoutACopyInTheTrash();
    void aServerWithoutHooksAnswersErrorsAndKeepsRunning();
    void aNewShowNamedDecomposedIsCreatedComposed();
};

static QString toolCall(const QString &tool, const QString &arguments)
{
    return R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":")" + tool + R"(","arguments":)" +
           arguments + "}}";
}

static QString showAt(const QString &path, const QString &title)
{
    return R"({"path":")" + path + R"(","show":{"format":1,"title":")" + title + R"("}})";
}

static CheckReport unchecked(const QString &path)
{
    return CheckReport::failed(path, QStringLiteral("not checked"));
}

void TestCore::aRowDragIsNeverTakenForExplorerFiles()
{
    QCOMPARE(classifyDrop({{"text/plain"}}), DropKind::row);
    QCOMPARE(classifyDrop({{"text/uri-list", "text/plain"}}), DropKind::files);
    QCOMPARE(classifyDrop({{"text/plain"}, {"text/uri-list"}}), DropKind::files);
    QCOMPARE(classifyDrop({}), DropKind::none);
    QCOMPARE(classifyDrop({{"image/png"}}), DropKind::none);
}

void TestCore::stressStepsPickTheSixKeysAtHumanIntervals()
{
    // Seeded, so a failing run can be replayed.
    QRandomGenerator generator(42);
    std::vector<Command> seen;
    for (int index = 0; index < 1000; ++index) {
        const StressRun::Step step = StressRun::step(generator);
        QVERIFY(std::count(StressRun::commands.begin(), StressRun::commands.end(), step.command));
        QVERIFY(step.delay >= StressRun::shortestInterval && step.delay <= StressRun::longestInterval);
        if (!std::count(seen.begin(), seen.end(), step.command))
            seen.push_back(step.command);
    }
    QCOMPARE(seen.size(), size_t(6));
    for (const Command::Kind never : {Command::Kind::toggleMute, Command::Kind::playPause})
        QVERIFY(!std::count(StressRun::commands.begin(), StressRun::commands.end(), Command{never}));
}

void TestCore::clockTextOfNoNumberIsZero()
{
    QCOMPARE(Clock::text(std::nan("")), QStringLiteral("0:00"));
    QCOMPARE(Clock::text(std::numeric_limits<double>::infinity()), QStringLiteral("0:00"));
}

// Swift throws the operating system's error here; the port names the folder as a missing show.
void TestCore::aMissingFolderIsNamed()
{
    QTemporaryDir dir;
    const QString folder = dir.filePath("gone");
    try {
        ShowLoader::movieFromFolder(folder);
        QFAIL("read a missing folder");
    } catch (const ShowError &error) {
        QVERIFY(error == (ShowError{ShowError::Kind::fileMissing, folder}));
    }
    QVERIFY_THROWS_EXCEPTION(ShowError, ShowLoader::importFolder(folder));
}

// The vectors mask this name: local time differs per machine. TZ fixes it here; both C runtimes read it.
void TestCore::aBrokenSlotsFileIsSetAsideUnderItsLocalTime()
{
    qputenv("TZ", "XYZ-5:30");
    const QDateTime instant = QDateTime::fromSecsSinceEpoch(1700000000, QTimeZone::UTC);
    QCOMPARE(SlotSet::brokenPath("C:/Users/op/AppData/Roaming/Subito/slots.json", instant),
             QStringLiteral("C:/Users/op/AppData/Roaming/Subito/slots.broken-20231115-034320.json"));
    QCOMPARE(SlotSet::brokenPath("slots.json", instant), QStringLiteral("slots.broken-20231115-034320.json"));
    QCOMPARE(SlotSet::brokenPath("/x.json", instant), QStringLiteral("/x.broken-20231115-034320.json"));
    qunsetenv("TZ");
}

void TestCore::theClaudeCodeCommandQuotesThePathForPowerShell()
{
    QCOMPARE(ClaudeSetup::codeCommand("Subito", "C:\\Program Files\\Subito\\Subito.exe"),
             QStringLiteral("claude mcp remove --scope user subito 2>$null; claude mcp add --scope user subito '--' "
                            "\"C:\\Program Files\\Subito\\Subito.exe\" --mcp"));
    // Inside double quotes PowerShell expands $, escapes with ` and closes on curly quotes too.
    QCOMPARE(ClaudeSetup::codeCommand("Subito", QString::fromUtf8("D:\\$env `x“a”„'\\Subito.exe")),
             QString::fromUtf8("claude mcp remove --scope user subito 2>$null; claude mcp add --scope user subito '--' "
                               "\"D:\\`$env ``x`“a`”`„'\\Subito.exe\" --mcp"));
}

// Explorer's "run from the zip" and the archivers all extract under %TEMP%; Explorer's folder is also named *.zip.
void TestCore::aZipOrTheTempFolderIsATemporaryLocation()
{
    const QString temp = QStringLiteral("C:\\Users\\op\\AppData\\Local\\Temp");
    QVERIFY(ClaudeSetup::isTemporaryLocation(
        "C:\\Users\\op\\AppData\\Local\\Temp\\Temp1_Subito-0.5.0-windows-x64.zip\\Subito\\Subito.exe", temp));
    QVERIFY(ClaudeSetup::isTemporaryLocation("c:/users/OP/appdata/local/temp/7zS1A2B/Subito.exe", temp + '\\'));
    QVERIFY(ClaudeSetup::isTemporaryLocation("D:\\Downloads\\Subito-0.5.0-windows-x64.ZIP\\Subito\\Subito.exe", temp));
    QVERIFY(!ClaudeSetup::isTemporaryLocation("C:\\Users\\op\\Subito\\Subito.exe", temp));
    // A sibling whose name starts like the temp folder is no temp folder.
    QVERIFY(!ClaudeSetup::isTemporaryLocation("C:\\Users\\op\\AppData\\Local\\Temporary\\Subito.exe", temp));
    QVERIFY(!ClaudeSetup::isTemporaryLocation("C:\\Subito.zip.d\\Subito.exe", temp));
    QVERIFY(!ClaudeSetup::isTemporaryLocation("C:\\Subito\\Subito.exe", {}));
}

// Windows names ignore case, so a show open as GALA.movie.json is the file gala.movie.json.
void TestCore::theWriteGuardIgnoresCase()
{
    QTemporaryDir dir;
    const QString root = QFileInfo(dir.path()).canonicalFilePath();
    MCPServer server;
    server.name = QStringLiteral("Subito");
    server.check = unchecked;
    server.openFiles = [&] { return std::optional(QStringList{root + "/GALA.movie.json"}); };
    const std::optional<QString> reply = server.handle(toolCall("write_show", showAt(root + "/gala.movie.json", "T")));
    QVERIFY(reply && reply->contains(QLatin1String("gala.movie.json is open in Subito")));
    QVERIFY(!QFileInfo::exists(root + "/gala.movie.json"));
}

// A trash that cannot take the old file, or no trash at all, leaves the show as it was.
void TestCore::aShowIsNeverReplacedWithoutACopyInTheTrash()
{
    QTemporaryDir dir;
    const QString file = QFileInfo(dir.path()).canonicalFilePath() + "/a.movie.json";
    const QByteArray before = R"({ "format": 1, "title": "A" })";
    QFile show(file);
    QVERIFY(show.open(QIODevice::WriteOnly) && show.write(before) == before.size());
    show.close();
    MCPServer server;
    server.check = unchecked;
    server.openFiles = [] { return std::optional(QStringList()); };
    for (const bool declines : {true, false}) {
        if (declines)
            server.trash = [](const QString &) { return std::optional<QString>(); };
        else
            server.trash = nullptr;
        const std::optional<QString> reply = server.handle(toolCall("write_show", showAt(file, "B")));
        QVERIFY(reply && reply->contains(R"("isError":true)"));
        QVERIFY(reply->contains(QLatin1String("Not written: a.movie.json could not be moved to the trash first")));
        QVERIFY(show.open(QIODevice::ReadOnly));
        QCOMPARE(show.readAll(), before);
        show.close();
    }
}

// Missing hooks fail closed and a throwing one costs one answer: the server answers the next line.
void TestCore::aServerWithoutHooksAnswersErrorsAndKeepsRunning()
{
    QTemporaryDir dir;
    const QString file = QFileInfo(dir.path()).canonicalFilePath() + "/a.movie.json";
    const QString ping = R"({"jsonrpc":"2.0","id":1,"method":"ping"})";
    const QString alive = R"({"id":1,"jsonrpc":"2.0","result":{}})";
    // read_show needs no hook.
    const QList<QPair<QString, QString>> calls = {
        {"show_file_format", "{}"}, {"write_show", showAt(file, "T")}, {"check_show", R"({"path":")" + file + R"("})"}};
    const MCPServer bare;
    for (const auto &[tool, arguments] : calls) {
        const std::optional<QString> reply = bare.handle(toolCall(tool, arguments));
        QVERIFY2(reply && reply->contains(R"("isError":true)"), qPrintable(tool));
        QCOMPARE(bare.handle(ping).value_or(QString()), alive);
    }
    QVERIFY(!QFileInfo::exists(file));
    MCPServer throwing;
    throwing.check = [](const QString &) -> CheckReport { throw std::runtime_error("probe crashed"); };
    throwing.openFiles = [] { return std::optional(QStringList()); };
    throwing.log = [](const QString &) { throw std::runtime_error("log disk full"); };
    const std::optional<QString> checked = throwing.handle(toolCall("check_show", calls[2].second));
    QVERIFY(checked && checked->contains(R"("text":"probe crashed","type":"text"}],"isError":true)"));
    const std::optional<QString> written = throwing.handle(toolCall("write_show", calls[1].second));
    QVERIFY(written && written->contains(QLatin1String("Written, but checking it failed: probe crashed")));
    QVERIFY(QFileInfo::exists(file));
    QCOMPARE(throwing.handle(ping).value_or(QString()), alive);
}

// Windows keeps a name as written; a name sent decomposed, as macOS spells it, is created composed.
void TestCore::aNewShowNamedDecomposedIsCreatedComposed()
{
#ifndef Q_OS_WIN
    QSKIP("Qt on macOS stores every file name decomposed");
#endif
    QTemporaryDir dir;
    const QString root = QFileInfo(dir.path()).canonicalFilePath();
    const QString decomposed = QString::fromUtf8("Pro\u0301ba.movie.json");
    MCPServer server;
    server.check = unchecked;
    server.openFiles = [] { return std::optional(QStringList()); };
    const std::optional<QString> reply = server.handle(toolCall("write_show", showAt(root + '/' + decomposed, "T")));
    QVERIFY(reply && reply->contains(R"("isError":false)"));
    QStringList names;
    for (const auto &entry : std::filesystem::directory_iterator(root.toStdU16String()))
        names.append(QString::fromStdString(entry.path().filename().u8string()));
    QCOMPARE(names, QStringList{decomposed.normalized(QString::NormalizationForm_C)});
}

QTEST_GUILESS_MAIN(TestCore)
#include "tst_core.moc"
