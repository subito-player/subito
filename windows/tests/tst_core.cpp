#include "clock.h"
#include "dropkind.h"
#include "showloader.h"
#include "slots.h"
#include "stress.h"

#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <cmath>
#include <limits>

// Core behaviour the shared vectors cannot carry: Qt's drag formats, randomness, NaN, local time, OS-worded errors.
class TestCore : public QObject
{
    Q_OBJECT

private slots:
    void aRowDragIsNeverTakenForExplorerFiles();
    void stressStepsPickTheSixKeysAtHumanIntervals();
    void clockTextOfNoNumberIsZero();
    void aMissingFolderIsNamed();
    void aBrokenSlotsFileIsSetAsideUnderItsLocalTime();
};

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

QTEST_GUILESS_MAIN(TestCore)
#include "tst_core.moc"
