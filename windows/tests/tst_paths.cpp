#include "paths.h"
#include "recovery.h"
#include "showdocument.h"
#include "showloader.h"
#include "showstate.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <variant>

// The Windows path rules of docs/windows-plan.md, and the core reading and writing files under them.
class TestPaths : public QObject
{
    Q_OBJECT

private slots:
    void separatorsReadBothWaysAndWriteSlash();
    void absoluteIsDriveUncOrLeadingSlash();
    void dotsNeverClimbAboveTheRoot();
    void caseAndFormAreIgnoredInEquality();
    void nfdNamesMatchNfcEntries();
    void concertFromAMacLoadsWithBackslashesAndNfdNames();
    void homeIsTheUserProfile();
    void macPathIsMissingOnWindows();
    void missingFileIsNamed();
    void saveKeepsTheStoredSpelling();
    void loadRefusesNestingClipsInConcertsAndMissingMovies();
    void numberJsonCannotHoldFailsTheFile();
    void savesTextAndRefusesNaN();
    void recoveryKnowsTheShowInAnyCaseOrForm();
    void aReplacedClipKeepsABackslashFolder();
    void missingTargetsAreCleanedWithinTheirRoot();
};

static const QString nfc = QStringLiteral("Showman v\u00e1gott");
static const QString nfd = QStringLiteral("Showman va\u0301gott");

static void write(const QString &path, const QByteArray &bytes)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
}

static QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

template <typename F> static std::optional<ShowError> showError(F body)
{
    try {
        body();
    } catch (const ShowError &error) {
        return error;
    }
    return std::nullopt;
}

void TestPaths::separatorsReadBothWaysAndWriteSlash()
{
    const QString file = QStringLiteral("C:/shows/gala/gala.concert.json");
    QCOMPARE(ShowLoader::resolve("clips\\01_x.mp4", file), QStringLiteral("C:/shows/gala/clips/01_x.mp4"));
    QCOMPARE(ShowLoader::resolve("..\\media/01_x.mp4", "C:\\shows\\gala\\gala.concert.json"),
             QStringLiteral("C:/shows/media/01_x.mp4"));
    QCOMPARE(ShowLoader::relativePath("C:\\shows\\gala\\clips\\01_x.mp4", file), QStringLiteral("clips/01_x.mp4"));
    QCOMPARE(ShowLoader::relativePath("C:/shows/other/01_x.mp4", file), QStringLiteral("C:/shows/other/01_x.mp4"));
    QCOMPARE(ShowLoader::relativePath("C:/shows/gala2/01_x.mp4", file), QStringLiteral("C:/shows/gala2/01_x.mp4"));
    QCOMPARE(ShowLoader::relativePath("C:/shows/gala", file), QStringLiteral("C:/shows/gala"));

    const Clip clip{"clips\\07_the_greatest_show.mp4"};
    QVERIFY(clip.resolvedNumber());
    QCOMPARE(*clip.resolvedNumber(), qint64(7));
    QCOMPARE(clip.resolvedTitle(), QStringLiteral("The Greatest Show"));
}

void TestPaths::absoluteIsDriveUncOrLeadingSlash()
{
    for (const char *path : {"C:/x.mp4", "c:\\x.mp4", "D:", "\\\\nas\\show\\x.mp4", "//nas/show", "/Users/x.mp4"})
        QVERIFY2(paths::isAbsolute(path), path);
    for (const char *path : {"x.mp4", "clips\\x.mp4", "C:x.mp4", "1:/x.mp4", "~/x.mp4"})
        QVERIFY2(!paths::isAbsolute(path), path);

    // As written, as Foundation keeps an absolute path.
    const QString file = QStringLiteral("C:/shows/gala.concert.json");
    QCOMPARE(ShowLoader::resolve("\\\\nas\\show\\01.mp4", file), QStringLiteral("//nas/show/01.mp4"));
    QCOMPARE(ShowLoader::resolve("D:/media/../01.mp4", file), QStringLiteral("D:/media/../01.mp4"));
}

void TestPaths::dotsNeverClimbAboveTheRoot()
{
    QCOMPARE(ShowLoader::resolve("../../../x.mp4", "C:/a/b.json"), QStringLiteral("C:/x.mp4"));
    QCOMPARE(ShowLoader::resolve("../../x.mp4", "//nas/show/a/b.json"), QStringLiteral("//nas/show/x.mp4"));
    QCOMPARE(ShowLoader::resolve("../x.mp4", "/a.json"), QStringLiteral("/x.mp4"));
    // Foundation removes dot segments but keeps an empty one.
    QCOMPARE(ShowLoader::resolve("./clips//01.mp4", "/a/b.json"), QStringLiteral("/a/clips//01.mp4"));
}

void TestPaths::caseAndFormAreIgnoredInEquality()
{
    QVERIFY(paths::same("C:/Shows/Gala.concert.json", "c:\\shows\\gala.CONCERT.json"));
    QVERIFY(paths::same("C:/" + nfc, "C:/" + nfd));
    QVERIFY(!paths::same("C:/shows/a.mp4", "C:/shows/b.mp4"));
    QCOMPARE(ShowLoader::relativePath("C:/SHOWS/Gala/clips/x.mp4", "c:/shows/gala/gala.concert.json"),
             QStringLiteral("clips/x.mp4"));

    // The engine's report on the armed clip counts in whatever case and form the file comes back.
    Cue cue{Cue::Kind::clip};
    cue.url = "C:/Shows/" + nfc + "/01_x.mp4";
    ShowState state;
    state.replaceCues({cue});
    QVERIFY(state.handle(Command::armedReady(Slot::a, "c:/shows/" + nfd.toUpper() + "/01_X.MP4", 100), 0).empty());
    QVERIFY(state.armedReady());
}

void TestPaths::nfdNamesMatchNfcEntries()
{
    QCOMPARE(paths::matchingName({"other", nfc}, nfd), nfc);
    QCOMPARE(paths::matchingName({nfd}, nfc), nfd);
    QCOMPARE(paths::matchingName({nfc.toUpper()}, nfd), nfc.toUpper());
    QVERIFY(paths::matchingName({"Showman vagott"}, nfd).isEmpty());
}

void TestPaths::concertFromAMacLoadsWithBackslashesAndNfdNames()
{
    QTemporaryDir dir;
    const QString folder = dir.path() + '/' + nfc;
    write(
        folder + "/showman.movie.json",
        R"({ "format": 1, "title": "A", "items": [{ "type": "clip", "file": "clips\\01_a.mp4" }, { "type": "black" }]})");
    write(folder + "/clips/01_a.mp4", {});
    const QString concert = dir.filePath("gala.concert.json");
    const QString movie = nfd + "\\showman.movie.json";
    write(concert, QStringLiteral(R"({ "format": 1, "title": "Gala", "items": [{ "type": "black" },
        { "type": "movie", "file": "%1" }, { "type": "logo", "logo": 1 }]})")
                       .arg(QString(movie).replace("\\", "\\\\"))
                       .toUtf8());

    const LoadedConcert loaded = ShowLoader::loadConcert(concert);
    const std::vector<Cue> cues = ShowLoader::flatten(loaded);

    QCOMPARE(cues.size(), size_t(4));
    QCOMPARE(int(cues[0].kind), int(Cue::Kind::black));
    QVERIFY(!cues[0].movieIndex);
    QCOMPARE(int(cues[1].kind), int(Cue::Kind::clip));
    QVERIFY(cues[1].movieIndex == 0);
    QVERIFY(paths::same(cues[1].url, folder + "/clips/01_a.mp4"));
    QVERIFY(!paths::existing(cues[1].url).isEmpty());
    QVERIFY(cues[2].movieIndex == 0);
    QCOMPARE(int(cues[3].kind), int(Cue::Kind::logo));
    QVERIFY(!cues[3].movieIndex);
}

void TestPaths::homeIsTheUserProfile()
{
    const QString home = QDir::homePath();
    QCOMPARE(paths::expandHome("~"), home);
    QCOMPARE(paths::expandHome("~\\Movies\\Gala.concert.json"), home + "/Movies/Gala.concert.json");
    QCOMPARE(paths::expandHome("~other/x.json"), QStringLiteral("~other/x.json"));
    QCOMPARE(paths::expandHome("shows/~/x.json"), QStringLiteral("shows/~/x.json"));
#ifdef Q_OS_WIN
    QCOMPARE(home, QDir::fromNativeSeparators(qEnvironmentVariable("USERPROFILE")));
#endif
}

void TestPaths::macPathIsMissingOnWindows()
{
    // As written, so a show saved on Windows still names the Mac's file.
    QCOMPARE(ShowLoader::resolve("/Users/x/a.movie.json", "C:/shows/gala.concert.json"),
             QStringLiteral("/Users/x/a.movie.json"));
#ifndef Q_OS_WIN
    QSKIP("a leading '/' is a real path on the Mac");
#else
    QTemporaryDir dir;
    const QString movie = dir.filePath("a.movie.json");
    write(movie, R"({ "format": 1, "title": "A" })");
    const QString withoutDrive = movie.mid(2);
    const QString concert = dir.filePath("gala.concert.json");
    write(concert, QStringLiteral(R"({ "format": 1, "title": "G", "items": [{ "type": "movie", "file": "%1" }] })")
                       .arg(withoutDrive)
                       .toUtf8());
    const QString previous = QDir::currentPath();
    QVERIFY(QDir::setCurrent(dir.path()));
    const bool foundByWindows = QFileInfo::exists(withoutDrive);
    const bool missing = paths::existing(withoutDrive).isEmpty();
    const auto movieError = showError([&] { ShowLoader::loadMovie(withoutDrive); });
    const auto concertError = showError([&] { ShowLoader::loadConcert(concert); });
    QDir::setCurrent(previous);
    QVERIFY(foundByWindows);
    QVERIFY(missing);
    QVERIFY(movieError == (ShowError{ShowError::Kind::fileMissing, withoutDrive}));
    QVERIFY(concertError == (ShowError{ShowError::Kind::movieFileMissing, concert, {}, 0, withoutDrive}));
#endif
}

void TestPaths::missingFileIsNamed()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("gone.movie.json");
    QVERIFY(paths::existing(path).isEmpty());
    const auto error = showError([&] { ShowLoader::loadMovie(path); });
    QVERIFY(error);
    QVERIFY(*error == (ShowError{ShowError::Kind::fileMissing, path}));
    QVERIFY(error->description().contains(QDir::toNativeSeparators(path)));
}

void TestPaths::saveKeepsTheStoredSpelling()
{
    QTemporaryDir dir;
    const QString name = nfc + ".movie.json";
    const QString stored = dir.filePath(name);
    write(stored, R"({ "format": 1, "title": "Old" })");
    const QStringList variants = {dir.filePath(nfd + ".movie.json"), dir.filePath(nfc.toUpper() + ".movie.json")};
    for (const QString &variant : variants) {
        QCOMPARE(paths::existing(variant), stored);
        Movie movie;
        movie.title = "Saved through " + QString::number(variants.indexOf(variant));
        ShowLoader::save(movie, variant);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList{name});
        QCOMPARE(ShowLoader::loadMovie(stored).title, movie.title);
    }
}

void TestPaths::loadRefusesNestingClipsInConcertsAndMissingMovies()
{
    QTemporaryDir dir;
    const QString movie = dir.filePath("a.movie.json");
    write(movie, R"({ "format": 1, "title": "T", "items": [{ "type": "movie", "file": "b.movie.json" }] })");
    QVERIFY(showError([&] { ShowLoader::loadMovie(movie); }) ==
            (ShowError{ShowError::Kind::movieContainsMovie, movie}));

    const QString clips = dir.filePath("clips.concert.json");
    write(clips, R"({ "format": 1, "title": "T", "items": [{ "type": "clip", "file": "01_x.mp4" }] })");
    QVERIFY(showError([&] { ShowLoader::loadConcert(clips); }) == (ShowError{ShowError::Kind::concertHasClip, clips}));

    const QString gone = dir.filePath("gone.concert.json");
    write(gone, R"({ "format": 1, "title": "T", "items": [{ "type": "movie", "file": "old\\gone.movie.json" }] })");
    const auto error = showError([&] { ShowLoader::loadConcert(gone); });
    QVERIFY(error == (ShowError{ShowError::Kind::movieFileMissing, gone, {}, 0, "old\\gone.movie.json"}));
    QCOMPARE(error->description(),
             QStringLiteral("gone.concert.json refers to the movie old\\gone.movie.json, which does not exist."));

    const QString newer = dir.filePath("new.concert.json");
    write(newer, R"({ "format": 2, "title": "T", "items": [{ "type": "hologram" }] })");
    QVERIFY(showError([&] { ShowLoader::loadConcert(newer); }) ==
            (ShowError{ShowError::Kind::unsupportedFormat, newer, {}, 2}));
}

void TestPaths::numberJsonCannotHoldFailsTheFile()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("big.movie.json");
    for (const char *field : {R"("planned_end_s": 1e999)", R"("planned_end_s": -1e999)", R"("number": 1e999)"}) {
        write(path, QByteArray(R"({ "format": 1, "title": "T", "items": [{ "type": "clip", "file": "01_x.mp4", )") +
                        field + "}] }");
        // Foundation's text: the number fails the whole file, with no path.
        QVERIFY2(showError([&] { ShowLoader::loadMovie(path); }) ==
                     (ShowError{ShowError::Kind::invalidJSON, path, "The given data was not valid JSON."}),
                 field);
    }
}

void TestPaths::savesTextAndRefusesNaN()
{
    // The bytes are pinned by Tests/vectors/models.json; here the file: UTF-8, NFC, one newline, NaN refused.
    QTemporaryDir dir;
    const QString path = dir.filePath("show.movie.json");
    Movie movie;
    movie.title = nfd;
    movie.items.push_back({Item::Kind::clip, Clip{"01_x.mp4", {}, {}, 212.5}});
    ShowLoader::save(movie, path);
    const QByteArray saved = read(path);
    QCOMPARE(saved, (ShowLoader::text(movie) + '\n').toUtf8());
    QVERIFY(saved.contains(nfc.toUtf8()));
    ShowLoader::save(ShowLoader::loadMovie(path), path);
    QCOMPARE(read(path), saved);

    Movie broken;
    broken.items.push_back({Item::Kind::clip, Clip{"01_x.mp4", {}, {}, std::nan("")}});
    try {
        ShowLoader::save(broken, path);
        QFAIL("saved a NaN");
    } catch (const WriteError &error) {
        QCOMPARE(error.message, QStringLiteral("Unable to encode Double.nan directly in JSON."));
    }
    QCOMPARE(read(path), saved);
}

void TestPaths::recoveryKnowsTheShowInAnyCaseOrForm()
{
    RecoveryState state;
    state.showPath = "C:/Shows/" + nfc + "/Gala.concert.json";
    state.mode = Mode::concert;
    state.liveIndex = 3;
    state.livePosition = 134;
    const QString argument = "c:\\shows\\" + nfd + "\\gala.CONCERT.json";
    const LaunchPlan plan = Recovery::plan(state, argument);
    QCOMPARE(int(plan.kind), int(LaunchPlan::Kind::recover));
    QCOMPARE(plan.show, argument);
    QCOMPARE(int(Recovery::plan(state, QStringLiteral("C:/Shows/other.concert.json")).kind),
             int(LaunchPlan::Kind::open));
}

void TestPaths::aReplacedClipKeepsABackslashFolder()
{
    Movie movie;
    movie.items.push_back({Item::Kind::clip, Clip{"clips\\01_x.mkv"}});
    const ShowDocument document(movie, QStringLiteral("C:/shows/a.movie.json"));
    Edit edit;
    edit.kind = Edit::Kind::replaceClipFile;
    edit.place = {QStringLiteral("C:/shows/a.movie.json"), 0};
    edit.file = QStringLiteral("C:\\shows\\clips\\01_x.mp4");
    const auto outcome = document.apply(edit, std::nullopt);
    QVERIFY(std::holds_alternative<EditResult>(outcome));
    const Item &item = std::get<EditResult>(outcome).document.movies().begin()->second.items.front();
    QCOMPARE(item.clip.file, QStringLiteral("clips\\01_x.mp4"));
    QCOMPARE(item.clip.title, std::nullopt);
}

void TestPaths::missingTargetsAreCleanedWithinTheirRoot()
{
    const QString file = QStringLiteral("C:/shows/gala/gala.concert.json");
    QCOMPARE(ShowLoader::relativePath("C:/shows/gala/x/../clips/./01.mp4", file), QStringLiteral("clips/01.mp4"));
    QCOMPARE(ShowLoader::relativePath("C:\\shows\\gala\\..\\other\\\\01.mp4", file),
             QStringLiteral("C:/shows/other/01.mp4"));
    QCOMPARE(ShowLoader::relativePath("C:/../../01.mp4", file), QStringLiteral("C:/01.mp4"));
    // As text, so the test never waits on the network.
    QCOMPARE(paths::clean("//nas/show/a/../../../01.mp4"), QStringLiteral("//nas/show/01.mp4"));
    QCOMPARE(paths::clean("\\\\nas\\show\\.\\clips//01.mp4"), QStringLiteral("//nas/show/clips/01.mp4"));
    QCOMPARE(paths::clean("//nas/show"), QStringLiteral("//nas/show"));
    // "C:x" is no drive root but a name, as on the Mac, so it stays inside the show folder.
    QCOMPARE(ShowLoader::resolve("C:x.mp4", file), QStringLiteral("C:/shows/gala/C:x.mp4"));
    QCOMPARE(ShowLoader::relativePath("C:/shows/gala/C:x.mp4", file), QStringLiteral("C:x.mp4"));
}

QTEST_GUILESS_MAIN(TestPaths)
#include "tst_paths.moc"
