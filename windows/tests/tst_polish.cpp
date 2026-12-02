#include "advancedpanel.h"
#include "appinfo.h"
#include "appmodel.h"
#include "claudeconnect.h"
#include "claudesetup.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <memory>

// W6 on the Windows path: the cheat sheet and ? list in Windows key names, the update check with the Windows zip,
// the stress runner, and the Claude Code command's Copy.
class TestPolish : public QObject
{
    Q_OBJECT

private slots:
    void theCheatSheetAndKeyListNameCtrlAndAlt();
    void aReleaseWithTheWindowsZipShowsTheBadge();
    void theUpdateCheckNeverRunsInConcert();
    void anyKeyStopsTheStressRun();
    void aClickDuringARunStopsItAndDoesOnlyItsOwnAction();
    void startTakesTheKeysFromATextField();
    void theCountFieldGivesTheKeysBackOnAClickOrAnotherWindow();
    void copyPutsTheCorePowerShellLineOnTheClipboard();
    void copyIsRefusedFromAZipOrTheTempFolder();
};

namespace {
class FakePlayer : public Player
{
public:
    std::vector<Effects> applied;

    void apply(const Effects &effects) override { applied.push_back(effects); }
    void setPictures(const std::vector<std::optional<LogoFile>> &) override {}
    bool showable(int) const override { return false; }
    std::optional<PlayTime> time(Slot) const override { return std::nullopt; }
    QString file(Slot) const override { return {}; }
    void setDefaultBreakTitle(const QString &) override {}
};

// A model in a settings folder of its own, on a clock the test moves; nothing ever opens a browser.
struct Rig
{
    QTemporaryDir folder;
    FakePlayer player;
    double now = 0;
    std::unique_ptr<Settings> settings;
    std::unique_ptr<AppModel> model;
    std::vector<QUrl> opened;

    Rig()
    {
        settings = std::make_unique<Settings>(folder.path());
        model = std::make_unique<AppModel>(&player, settings.get(), [this] { return now; });
        model->setOpener([this](const QUrl &url) {
            opened.push_back(url);
            return true;
        });
    }

    void switchTo(Mode mode)
    {
        model->requestMode(mode);
        model->requestMode(mode);
    }
};

KeyPress press(int key, Qt::KeyboardModifiers modifiers = {}, quint32 scanCode = 0, const QString &character = {})
{
    KeyPress result;
    result.key = key;
    result.modifiers = modifiers;
    result.scanCode = scanCode;
    result.character = character;
    return result;
}

const KeyPress advancedKey = press(Qt::Key_D, Qt::ControlModifier | Qt::AltModifier, 0x20, "D");

QString release(const QString &tag, const QString &asset)
{
    return QString(R"({"tag_name": "%1", "draft": false, "prerelease": false,
        "html_url": "https://github.com/subito-player/subito/releases/tag/%1",
        "assets": [{"name": "%2", "browser_download_url": "https://github.com/subito-player/subito/releases/download/%1/%2"}]})")
        .arg(tag, asset);
}

// The control window in small: it takes the show keys, holds a GO button and the Advanced panel.
class KeyHost : public QWidget
{
public:
    explicit KeyHost(AppModel *model) : m_model(model)
    {
        setFocusPolicy(Qt::StrongFocus);
        resize(1300, 800);
        auto *above = new QWidget(this);
        above->setGeometry(0, 0, 1300, 40);
        auto *below = new QWidget(this);
        below->setGeometry(0, 760, 1300, 40);
        go = new QPushButton(QStringLiteral("GO"), this);
        go->setFocusPolicy(Qt::NoFocus);
        go->setGeometry(20, 300, 200, 80);
        QObject::connect(go, &QPushButton::clicked, model, [model] { model->send({Command::Kind::go}); });
        field = new QLineEdit(this);
        field->setGeometry(20, 400, 200, 30);
        panel = new AdvancedPanel(model, this, above, below, this);
    }

    QPushButton *go = nullptr;
    QLineEdit *field = nullptr;
    AdvancedPanel *panel = nullptr;

    QLineEdit *count() const { return panel->findChild<QLineEdit *>(); }
    QPushButton *button(const QString &text) const
    {
        for (QPushButton *each : panel->findChildren<QPushButton *>()) {
            if (each->text() == text)
                return each;
        }
        return nullptr;
    }

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (m_model->keyPress(KeyPress::from(*event)))
            event->accept();
    }
    bool focusNextPrevChild(bool) override { return false; }

private:
    AppModel *m_model;
};

bool showHost(QWidget &host)
{
    host.show();
    host.activateWindow();
    return QTest::qWaitForWindowActive(&host);
}

bool showed(const Effects &effects, Effect::Kind kind)
{
    return std::any_of(effects.begin(), effects.end(), [kind](const Effect &effect) { return effect.kind == kind; });
}

QString read(const QUrl &url)
{
    QFile file(url.toLocalFile());
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}
} // namespace

// Written from the loaded map with Windows names: Ctrl and Alt, never Cmd or Opt, and Hungarian key names in HU.
void TestPolish::theCheatSheetAndKeyListNameCtrlAndAlt()
{
    Rig rig;
    rig.model->openCheatSheet();
    QCOMPARE(rig.opened.size(), size_t(1));
    QCOMPARE(QFileInfo(rig.opened[0].toLocalFile()).fileName(), QStringLiteral("cheatsheet.html"));
    const QString hungarian = read(rig.opened[0]);
    for (const char *expected : {"Puskalap", "Ctrl+Alt+D", "Alt+←", "Alt+Shift+→", "Ctrl+Q", "Szóköz", "Num Enter"})
        QVERIFY2(hungarian.contains(QString::fromUtf8(expected)), expected);
    for (const char *mac : {"Cmd", "Opt", "⌘", "⌥"})
        QVERIFY2(!hungarian.contains(QString::fromUtf8(mac)), mac);

    rig.model->setLang(Lang::en);
    rig.model->openCheatSheet();
    QCOMPARE(rig.opened.size(), size_t(2));
    const QString english = read(rig.opened[1]);
    for (const char *expected : {"Cheat sheet", "Ctrl+Alt+D", "Space", "Keypad Enter"})
        QVERIFY2(english.contains(QString::fromUtf8(expected)), expected);
    QVERIFY(!english.contains(QString::fromUtf8("Szóköz")));

    // The ? list reads the same rows.
    QStringList keys;
    for (const CheatSheet::Section &section : rig.model->keySections()) {
        for (const CheatSheet::Row &row : section.rows)
            keys << row.keys;
    }
    QVERIFY(keys.contains("Ctrl+Alt+D"));
    QVERIFY(keys.contains("Ctrl+Q"));
    QVERIFY(!keys.join(' ').contains("Cmd") && !keys.join(' ').contains("Opt"));

    // It hands the focus to the browser, so never in concert.
    rig.switchTo(Mode::concert);
    QCOMPARE(rig.model->state().mode(), Mode::concert);
    rig.model->openCheatSheet();
    QCOMPARE(rig.opened.size(), size_t(2));
}

// GitHub's answer through the core's Windows rule: a badge for a newer release with the Windows zip, none without.
void TestPolish::aReleaseWithTheWindowsZipShowsTheBadge()
{
    Rig rig;
    std::vector<QUrl> asked;
    QString answer = release("v99.0.0", "Subito-99.0.0-windows-x64.zip");
    rig.model->updates().setFetch([&](const QUrl &url, const UpdateChecker::Done &done) {
        asked.push_back(url);
        done({200, answer.toUtf8()});
    });
    rig.model->checkForUpdates();
    QCOMPARE(asked.size(), size_t(1));
    QCOMPARE(asked[0].toString(),
             "https://api.github.com/repos/" + QString(AppInfo::updateRepository) + "/releases/latest");
    const auto update = rig.model->availableUpdate();
    QVERIFY(update);
    QCOMPARE(update->first.description(), QStringLiteral("99.0.0"));
    const QString zip = QStringLiteral(
        "https://github.com/subito-player/subito/releases/download/v99.0.0/Subito-99.0.0-windows-x64.zip");
    QCOMPARE(update->second, zip);
    rig.model->openUpdate();
    QCOMPARE(rig.opened.size(), size_t(1));
    QCOMPARE(rig.opened[0].toString(), zip);

    // Only the Mac disk image: the release page would offer nothing for Windows, so no badge.
    answer = release("v99.0.0", "Subito-99.0.0.dmg");
    rig.model->checkForUpdates();
    QVERIFY(!rig.model->availableUpdate());
    const auto *failure = std::get_if<Update::Failure>(&*rig.model->updates().result());
    QVERIFY(failure);
    QCOMPARE(failure->kind, Update::Failure::Kind::noRelease);

    answer = release("v0.0.1", "Subito-0.0.1-windows-x64.zip");
    rig.model->checkForUpdates();
    QVERIFY(!rig.model->availableUpdate());
    QVERIFY(std::holds_alternative<Update::Verdict>(*rig.model->updates().result()));

    rig.model->updates().setFetch([](const QUrl &, const UpdateChecker::Done &done) { done({403, {}}); });
    rig.model->checkForUpdates();
    QCOMPARE(std::get<Update::Failure>(*rig.model->updates().result()).status, 403);
    rig.model->updates().setFetch([](const QUrl &, const UpdateChecker::Done &done) { done({}); });
    rig.model->checkForUpdates();
    QCOMPARE(std::get<Update::Failure>(*rig.model->updates().result()).kind, Update::Failure::Kind::network);

    // A valid release padded past the cap: the size alone makes it malformed.
    QString padded = release("v99.0.0", "Subito-99.0.0-windows-x64.zip");
    padded.insert(1, "\"body\": \"" + QString(int(UpdateChecker::maxBodyBytes), 'x') + "\", ");
    rig.model->updates().setFetch([&](const QUrl &, const UpdateChecker::Done &done) { done({200, padded.toUtf8()}); });
    rig.model->checkForUpdates();
    QCOMPARE(std::get<Update::Failure>(*rig.model->updates().result()).kind, Update::Failure::Kind::malformed);
    QVERIFY(!rig.model->availableUpdate());
}

// Concert sends no request, drops the answer of one in flight, shows no badge and opens no download.
void TestPolish::theUpdateCheckNeverRunsInConcert()
{
    Rig rig;
    int requests = 0;
    UpdateChecker::Done pending;
    rig.model->updates().setFetch([&](const QUrl &, const UpdateChecker::Done &done) {
        ++requests;
        pending = done;
    });
    rig.model->checkForUpdates();
    QCOMPARE(requests, 1);
    QVERIFY(rig.model->updates().checking());
    rig.switchTo(Mode::concert);
    QCOMPARE(rig.model->state().mode(), Mode::concert);
    QVERIFY(!rig.model->updates().checking());
    pending({200, release("v99.0.0", "Subito-99.0.0-windows-x64.zip").toUtf8()});
    QVERIFY(!rig.model->updates().result());
    rig.model->checkForUpdates();
    QCOMPARE(requests, 1);

    // A badge found in rehearsal is gone in concert, and its click does nothing there.
    rig.switchTo(Mode::rehearsal);
    rig.model->updates().setFetch([](const QUrl &, const UpdateChecker::Done &done) {
        done({200, release("v99.0.0", "Subito-99.0.0-windows-x64.zip").toUtf8()});
    });
    rig.model->checkForUpdates();
    QVERIFY(rig.model->availableUpdate());
    rig.switchTo(Mode::concert);
    QVERIFY(!rig.model->availableUpdate());
    rig.model->openUpdate();
    QVERIFY(rig.opened.empty());
}

// The runner presses like the keyboard; the key that stops it, any key, does nothing else.
void TestPolish::anyKeyStopsTheStressRun()
{
    Rig rig;
    rig.model->keyPress(advancedKey);
    QVERIFY(rig.model->advanced().isOpen());
    rig.model->advanced().stressCount = "200";
    rig.model->advanced().startStress();
    QVERIFY(rig.model->advanced().stressRunning());
    QCOMPARE(rig.model->advanced().stress()->total(), qint64(200));
    QTRY_VERIFY_WITH_TIMEOUT(rig.model->advanced().stress()->done() > 0, 3000);

    const size_t sent = rig.player.applied.size();
    rig.model->keyPress(press(Qt::Key_Return, {}, 0x1C));
    QVERIFY(!rig.model->advanced().stressRunning());
    QCOMPARE(rig.player.applied.size(), sent);
    QCOMPARE(rig.model->lastKey()->result.kind, KeyResult::Kind::stressStopped);
    const qint64 done = rig.model->advanced().stress()->done();
    QTest::qWait(int(StressRun::longestInterval * 1000) + 100);
    QCOMPARE(rig.model->advanced().stress()->done(), done);
    QCOMPARE(rig.player.applied.size(), sent);

    // A modifier alone is no chord, and still a key.
    rig.model->advanced().startStress();
    QVERIFY(rig.model->advanced().stressRunning());
    rig.model->keyPress(press(Qt::Key_Shift, Qt::ShiftModifier, 0x2A));
    QVERIFY(!rig.model->advanced().stressRunning());

    // Never in concert: a mode click stops a run, and none starts there.
    rig.model->advanced().startStress();
    rig.switchTo(Mode::concert);
    QVERIFY(!rig.model->advanced().stressRunning());
    rig.model->advanced().startStress();
    QVERIFY(!rig.model->advanced().stressRunning());
}

// Any operator action stops a run before it does its own thing, so no random press lands after a click.
void TestPolish::aClickDuringARunStopsItAndDoesOnlyItsOwnAction()
{
    Rig rig;
    rig.model->replaceCues({Cue(), Cue()});
    Advanced &advanced = rig.model->advanced();

    advanced.startStress();
    QVERIFY(advanced.stressRunning());
    rig.player.applied.clear();
    rig.model->send({Command::Kind::go});
    QVERIFY(!advanced.stressRunning());
    QCOMPARE(rig.player.applied.size(), size_t(1));
    QVERIFY(showed(rig.player.applied[0], Effect::Kind::show));

    advanced.startStress();
    rig.player.applied.clear();
    rig.model->send(Command::toggleCover(Cover::black()));
    QVERIFY(!advanced.stressRunning());
    QCOMPARE(rig.player.applied.size(), size_t(1));
    QVERIFY(showed(rig.player.applied[0], Effect::Kind::setCover));

    for (const std::function<void()> &click : std::vector<std::function<void()>>{
             [&] { rig.model->clickPicture(1); }, [&] { rig.model->armIndex(1); },
             [&] { rig.model->setFilePickerOpen(true); }, [&] { rig.model->openCheatSheet(); }}) {
        advanced.startStress();
        QVERIFY(advanced.stressRunning());
        click();
        QVERIFY(!advanced.stressRunning());
    }
    rig.model->setFilePickerOpen(false);
    rig.player.applied.clear();
    QTest::qWait(int(StressRun::longestInterval * 1000) + 100);
    QVERIFY(rig.player.applied.empty());
}

// Keys typed into a field never reach the runner, so Start takes the focus first and any key stops the run.
void TestPolish::startTakesTheKeysFromATextField()
{
    Rig rig;
    KeyHost host(rig.model.get());
    QVERIFY(showHost(host));
    rig.model->advanced().toggle();
    QVERIFY(host.panel->isVisible());
    QPushButton *start = host.button(rig.model->texts().start());
    QVERIFY(start);
    for (QLineEdit *field : {host.field, host.count()}) {
        field->setFocus();
        QVERIFY(field->hasFocus());
        // click(), not a mouse press: Qt's click focus would already hand the keys to the host.
        start->click();
        QVERIFY(rig.model->advanced().stressRunning());
        QVERIFY(host.hasFocus());
        QTest::keyClick(&host, Qt::Key_X);
        QVERIFY(!rig.model->advanced().stressRunning());
    }
}

// As in the editor: a click on the show or another window in front ends the typing, so Space and Enter drive the show.
void TestPolish::theCountFieldGivesTheKeysBackOnAClickOrAnotherWindow()
{
    Rig rig;
    rig.model->replaceCues({Cue(), Cue()});
    KeyHost host(rig.model.get());
    QVERIFY(showHost(host));
    rig.model->advanced().toggle();
    QLineEdit *count = host.count();
    QVERIFY(count && count->isVisible());

    QTest::mouseClick(count, Qt::LeftButton);
    QVERIFY(count->hasFocus());
    QTest::keyClick(count, Qt::Key_Space);
    QVERIFY(!rig.model->lastKey());
    rig.player.applied.clear();
    QTest::mouseClick(host.go, Qt::LeftButton);
    QVERIFY(!count->hasFocus());
    QVERIFY(host.hasFocus());
    QCOMPARE(rig.player.applied.size(), size_t(1));
    QTest::keyClick(&host, Qt::Key_Space);
    QCOMPARE(rig.model->lastKey()->chord.key, QStringLiteral("Space"));

    QTest::mouseClick(count, Qt::LeftButton);
    QVERIFY(count->hasFocus());
    QWidget other;
    other.resize(200, 200);
    QVERIFY(showHost(other));
    host.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&host));
    QVERIFY(!count->hasFocus());
    QVERIFY(host.hasFocus());
    QTest::keyClick(&host, Qt::Key_Return);
    QCOMPARE(rig.model->lastKey()->chord.key, QStringLiteral("Enter"));
}

void TestPolish::copyPutsTheCorePowerShellLineOnTheClipboard()
{
    const QString exe = QString::fromUtf8("C:\\Users\\Ödön $x\\Subito\\Subito.exe");
    ClaudeConnect claude(exe, "C:\\Users\\Ödön $x\\AppData\\Local\\Temp");
    QCOMPARE(claude.codeCommand(), ClaudeSetup::codeCommand(AppInfo::name, exe));
    QGuiApplication::clipboard()->setText("before");
    claude.copyCodeCommand();
    QVERIFY(claude.copied() && !claude.refused());
    QCOMPARE(QGuiApplication::clipboard()->text(), ClaudeSetup::codeCommand(AppInfo::name, exe));
    // Labelled as PowerShell in both languages: cmd.exe would read the line differently.
    QVERIFY(Texts{Lang::hu}.claudeCodeCommand().contains("PowerShell"));
    QVERIFY(Texts{Lang::en}.claudeCodeCommand().contains("PowerShell"));
}

void TestPolish::copyIsRefusedFromAZipOrTheTempFolder()
{
    const QString temp = "C:\\Users\\op\\AppData\\Local\\Temp";
    for (const QString &exe :
         {QStringLiteral("C:\\Users\\op\\AppData\\Local\\Temp\\Temp1_Subito-0.5.0-windows-x64.zip\\"
                         "Subito\\Subito.exe"),
          QStringLiteral("D:\\Downloads\\Subito-0.5.0-windows-x64.zip\\Subito\\Subito.exe")}) {
        ClaudeConnect claude(exe, temp);
        QGuiApplication::clipboard()->setText("before");
        claude.copyCodeCommand();
        QVERIFY(claude.refused() && !claude.copied());
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("before"));
    }
    // Compared as the folders really are: a temp folder behind a symlink here, an 8.3 %TEMP% name on Windows.
    QTemporaryDir extracted;
    QFile exe(QDir(extracted.path()).filePath("Subito.exe"));
    QVERIFY(exe.open(QIODevice::WriteOnly));
    exe.close();
    ClaudeConnect claude(QFileInfo(exe).canonicalFilePath(), QDir::tempPath());
    claude.copyCodeCommand();
    QVERIFY(claude.refused());
}

int main(int argc, char *argv[])
{
    // Real widgets and clipboard, never this Mac's screen or pasteboard, whoever starts the test.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestPolish test;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&test, argc, argv);
}

#include "tst_polish.moc"
