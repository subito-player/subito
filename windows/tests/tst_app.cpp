#include "appinfo.h"
#include "appmodel.h"
#include "displays.h"
#include "keyinput.h"
#include "paths.h"
#include "platform/platform.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <set>

class TestApp : public QObject
{
    Q_OBJECT

private slots:
    void versionPrintsAppEnvNameAndVersionFile();
    void drillListMatchesTheHardwareRunSteps();
    void secondInstanceExits();
    void everyDefaultKeyDoesWhatTheMacAppDoes();
    void showStateVectorsReplayThroughKeys_data();
    void showStateVectorsReplayThroughKeys();
    void altIsOptAndCtrlIsCtrlOrCmd();
    void altGrNeverMatches();
    void winKeyNeverMatches();
    void keypadKeysByScanCodeWithNumLockOff();
    void heldKeysAndAltF4AreLeftAlone();
    void chordsThatCollideOnWindowsAreABrokenMap();
    void labelsNameAltAndCtrl();
    void defaultKeyMapIsWrittenOnceAndV02Upgraded();
    void refusedCoverPressShowsItsNotice();
    void seekBackReadsTheLivePosition();
    void quitNeedsTwoPressesAndConcertAClick();
    void logoutAndShutdownNeverQuit();
    void automaticClearsAPickWhoseDisplayIsGone();
    void focusLostBannerComesFirst();
    void breakCountdownCountsDownToNothing();
    void rolesFromScreensMatchTheVectors();
};

namespace {
QString readRepoFile(const char *name)
{
    QFile file(QString(SUBITO_ROOT) + '/' + name);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(file.readAll());
}

QJsonArray vectorCases(const char *module)
{
    QFile file(QString(SUBITO_ROOT) + "/Tests/vectors/" + module + ".json");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object()["cases"].toArray();
}

// Records what the model asks of the engine; pictures load unless the test says otherwise.
class FakePlayer : public Player
{
public:
    std::vector<Effects> applied;
    std::vector<std::optional<LogoFile>> pictures;
    std::set<int> broken;
    // Returned for any slot asked, as the live clip's time.
    std::optional<PlayTime> live;
    QString defaultBreakTitle;

    void apply(const Effects &effects) override { applied.push_back(effects); }
    void setPictures(const std::vector<std::optional<LogoFile>> &files) override { pictures = files; }
    bool showable(int number) const override
    {
        return number >= 1 && number <= int(pictures.size()) && pictures[number - 1] && !broken.count(number);
    }
    std::optional<PlayTime> time(Slot) const override { return live; }
    QString file(Slot) const override { return {}; }
    void setDefaultBreakTitle(const QString &title) override { defaultBreakTitle = title; }

    Effects take()
    {
        Effects all;
        for (const Effects &each : applied)
            all.insert(all.end(), each.begin(), each.end());
        applied.clear();
        return all;
    }
};

const QByteArray eightPictures = R"({"format": 1, "logos": ["/pictures/logo1.png", "/pictures/logo2.png"],
    "slots": [{"name": "Sponsor", "file": "/pictures/s1.png"}, {"name": "", "file": "/pictures/s2.png"},
              {"name": "", "file": "/pictures/s3.png"}, {"name": "", "file": "/pictures/s4.png"},
              {"name": "", "file": "/pictures/s5.png"}, {"name": "", "file": "/pictures/s6.png"}]})";

// A model in a settings folder of its own, on a clock the test moves.
struct Rig
{
    QTemporaryDir folder;
    FakePlayer player;
    double now = 0;
    std::unique_ptr<Settings> settings;
    std::unique_ptr<AppModel> model;

    // keymap.json and slots.json as the model finds them at launch; empty for none.
    explicit Rig(const QByteArray &keyMap = {}, const QByteArray &defaultSet = eightPictures)
    {
        write("keymap.json", keyMap);
        write("slots.json", defaultSet);
        settings = std::make_unique<Settings>(folder.path());
        model = std::make_unique<AppModel>(&player, settings.get(), [this] { return now; });
    }

    void write(const QString &name, const QByteArray &content)
    {
        if (content.isEmpty())
            return;
        QFile file(folder.filePath(name));
        if (file.open(QIODevice::WriteOnly))
            file.write(content);
    }
};

// --- A Windows keyboard: the codes Qt reports there for each key the tests press ---

struct WindowsKey
{
    int key = 0;
    quint32 scanCode = 0;
    QString character;
    bool keypad = false;
};

const QHash<QString, WindowsKey> &windowsKeys()
{
    static const QHash<QString, WindowsKey> keys = [] {
        QHash<QString, WindowsKey> table = {
            {"Enter", {Qt::Key_Return, 0x1C, {}}},
            {"KeypadEnter", {Qt::Key_Enter, 0x11C, {}, true}},
            {"Space", {Qt::Key_Space, 0x39, " "}},
            {"Left", {Qt::Key_Left, 0x14B, {}}},
            {"Right", {Qt::Key_Right, 0x14D, {}}},
            {"Up", {Qt::Key_Up, 0x148, {}}},
            {"Down", {Qt::Key_Down, 0x150, {}}},
            {"Home", {Qt::Key_Home, 0x147, {}}},
            {"F4", {Qt::Key_F4, 0x3E, {}}},
            {"KeypadPlus", {Qt::Key_Plus, 0x4E, "+", true}},
            {"KeypadMinus", {Qt::Key_Minus, 0x4A, "-", true}},
            {"B", {Qt::Key_B, 0x30, "B"}},
            {"D", {Qt::Key_D, 0x20, "D"}},
            {"L", {Qt::Key_L, 0x26, "L"}},
            {"M", {Qt::Key_M, 0x32, "M"}},
            {"Q", {Qt::Key_Q, 0x10, "Q"}},
            {"X", {Qt::Key_X, 0x2D, "X"}},
            {"Y", {Qt::Key_Y, 0x15, "Y"}},
        };
        const quint32 numpad[] = {0x52, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49};
        for (int digit = 0; digit <= 9; ++digit) {
            const QString text = QString::number(digit);
            table.insert(text, {Qt::Key_0 + digit, quint32(digit == 0 ? 0x0B : 0x01 + digit), text});
            // NumLock on: the digit itself, from the numpad's scan code.
            table.insert("Num" + text, {Qt::Key_0 + digit, numpad[digit], text, true});
        }
        return table;
    }();
    return keys;
}

// The press a chord name stands for: Opt and Alt are Alt, Ctrl and Cmd are Ctrl.
KeyPress press(const QString &name)
{
    QStringList parts = name.split('+');
    const WindowsKey key = windowsKeys().value(parts.takeLast());
    KeyPress result;
    result.key = key.key;
    result.scanCode = key.scanCode;
    result.character = key.character;
    if (key.keypad)
        result.modifiers |= Qt::KeypadModifier;
    for (const QString &modifier : parts) {
        if (modifier == QLatin1String("Shift"))
            result.modifiers |= Qt::ShiftModifier;
        else if (modifier == QLatin1String("Opt") || modifier == QLatin1String("Alt"))
            result.modifiers |= Qt::AltModifier;
        else
            result.modifiers |= Qt::ControlModifier;
    }
    return result;
}

// --- showstate.json in and out, as tst_vectors reads and writes it ---

const QString root = QStringLiteral("/vectors");

QString url(const QJsonValue &value)
{
    return root + value.toString().mid(5);
}

Slot slot(const QJsonValue &value)
{
    return value.toString() == QLatin1String("b") ? Slot::b : Slot::a;
}

std::pair<QString, QJsonValue> tagged(const QJsonValue &value)
{
    if (value.isString())
        return {value.toString(), QJsonValue()};
    const QJsonObject object = value.toObject();
    return {object.begin().key(), object.begin().value()};
}

Cover cover(const QJsonValue &value)
{
    const auto [name, payload] = tagged(value);
    return name == QLatin1String("black") ? Cover::black() : Cover::logo(payload.toInteger());
}

Cue cue(const QJsonValue &value)
{
    const QJsonObject fields = value.toObject();
    Cue cue;
    if (fields.contains("movie"))
        cue.movieIndex = int(fields["movie"].toInteger());
    const QString type = fields["type"].toString();
    if (type == QLatin1String("clip")) {
        cue.kind = Cue::Kind::clip;
        cue.url = url(fields["file"]);
        cue.clip.file = paths::fileName(cue.url);
        if (fields.contains("number"))
            cue.clip.number = fields["number"].toInteger();
        if (fields.contains("plannedEnd"))
            cue.clip.plannedEndS = fields["plannedEnd"].toDouble();
    } else if (type == QLatin1String("logo")) {
        cue.kind = Cue::Kind::logo;
        cue.logo = fields["logo"].toInteger();
    } else if (type == QLatin1String("break")) {
        cue.kind = Cue::Kind::breakScreen;
        cue.item.minutes = fields["minutes"].toDouble();
        cue.item.countdown = fields["countdown"].toBool();
        if (fields.contains("text"))
            cue.item.text = fields["text"].toString();
    }
    return cue;
}

std::vector<Cue> cues(const QJsonValue &value)
{
    std::vector<Cue> list;
    for (const QJsonValue &entry : value.toArray())
        list.push_back(cue(entry));
    return list;
}

Command command(const QString &name, const QJsonValue &payload)
{
    static const QHash<QString, Command::Kind> plain = {
        {"go", Command::Kind::go},
        {"playPause", Command::Kind::playPause},
        {"restartLive", Command::Kind::restartLive},
        {"armNext", Command::Kind::armNext},
        {"armPrevious", Command::Kind::armPrevious},
        {"toggleMute", Command::Kind::toggleMute},
        {"requestQuit", Command::Kind::requestQuit},
        {"confirmQuitByClick", Command::Kind::confirmQuitByClick},
    };
    if (plain.contains(name))
        return {plain.value(name)};
    if (name == QLatin1String("toggleCover"))
        return Command::toggleCover(cover(payload));
    if (name == QLatin1String("seekLive"))
        return Command::seekLive(payload.toDouble());
    if (name == QLatin1String("parkArmed"))
        return Command::parkArmed(payload.toDouble());
    if (name == QLatin1String("parkArmedAt"))
        return Command::parkArmedAt(payload.toDouble());
    if (name == QLatin1String("armNumber"))
        return Command::armNumber(payload.toInteger());
    if (name == QLatin1String("arm"))
        return Command::arm(payload.toInteger());
    if (name == QLatin1String("requestMode"))
        return Command::requestMode(modeNamed(payload.toString()).value_or(Mode::rehearsal));
    if (name == QLatin1String("armedReady")) {
        const QJsonObject fields = payload.toObject();
        return Command::armedReady(slot(fields["slot"]), url(fields["file"]), fields["duration"].toDouble());
    }
    return Command::liveEnded(slot(payload));
}

QJsonValue out(Slot value)
{
    return value == Slot::a ? "a" : "b";
}

QJsonValue out(const std::optional<Cover> &value)
{
    if (!value)
        return QJsonValue();
    if (value->kind == Cover::Kind::black)
        return "black";
    return QJsonObject{{"logo", value->number}};
}

QJsonValue out(const Base &base)
{
    switch (base.kind) {
    case Base::Kind::black:
        return "black";
    case Base::Kind::logo:
        return QJsonObject{{"logo", base.number}};
    case Base::Kind::breakScreen:
        return QJsonObject{{"break", QJsonObject{{"minutes", base.item.minutes},
                                                 {"countdown", base.item.countdown},
                                                 {"text", base.item.text ? QJsonValue(*base.item.text) : QJsonValue()},
                                                 {"startedAt", base.startedAt}}}};
    case Base::Kind::clip:
        break;
    }
    return QJsonObject{{"clip", out(base.slot)}};
}

QJsonValue out(const Notice &notice)
{
    switch (notice.kind) {
    case Notice::Kind::nothingArmed:
        return "nothingArmed";
    case Notice::Kind::armedNotReady:
        return "armedNotReady";
    case Notice::Kind::soundLockedInConcert:
        return "soundLockedInConcert";
    case Notice::Kind::confirmUnmute:
        return "confirmUnmute";
    case Notice::Kind::confirmMode:
        return QJsonObject{{"confirmMode", modeName(notice.mode)}};
    case Notice::Kind::confirmUnlock:
        return "confirmUnlock";
    case Notice::Kind::confirmQuit:
        return "confirmQuit";
    case Notice::Kind::confirmQuitClick:
        return "confirmQuitClick";
    case Notice::Kind::pictureEmpty:
        return QJsonObject{{"pictureEmpty", notice.picture}};
    case Notice::Kind::pictureCannotLoad:
        break;
    }
    return QJsonObject{{"pictureCannotLoad", QJsonObject{{"picture", notice.picture}, {"file", notice.file}}}};
}

QJsonValue path(const QString &file)
{
    const QString nfc = file.normalized(QString::NormalizationForm_C);
    return nfc.startsWith(root + '/') ? "$ROOT" + nfc.mid(root.size()) : nfc;
}

QJsonArray out(const Effects &effects)
{
    QJsonArray list;
    for (const Effect &effect : effects) {
        switch (effect.kind) {
        case Effect::Kind::load:
            list.append(QJsonObject{
                {"load", QJsonObject{{"slot", out(effect.slot)}, {"file", path(effect.file)}, {"at", effect.time}}}});
            break;
        case Effect::Kind::seekTo:
            list.append(QJsonObject{{"seekTo", QJsonObject{{"slot", out(effect.slot)}, {"to", effect.time}}}});
            break;
        case Effect::Kind::seekBy:
            list.append(QJsonObject{{"seekBy", QJsonObject{{"slot", out(effect.slot)}, {"by", effect.time}}}});
            break;
        case Effect::Kind::play:
            list.append(QJsonObject{{"play", out(effect.slot)}});
            break;
        case Effect::Kind::pause:
            list.append(QJsonObject{{"pause", out(effect.slot)}});
            break;
        case Effect::Kind::show:
            list.append(QJsonObject{{"show", out(effect.base)}});
            break;
        case Effect::Kind::setCover:
            list.append(QJsonObject{{"setCover", out(effect.cover)}});
            break;
        case Effect::Kind::setMuted:
            list.append(QJsonObject{{"setMuted", effect.muted}});
            break;
        case Effect::Kind::notice:
            list.append(QJsonObject{{"notice", out(effect.notice)}});
            break;
        case Effect::Kind::quit:
            list.append("quit");
            break;
        }
    }
    return list;
}

QJsonValue snapshot(const ShowState &state)
{
    const auto number = [](const std::optional<int> &value) { return value ? QJsonValue(*value) : QJsonValue(); };
    return QJsonObject{
        {"liveIndex", number(state.liveIndex())},
        {"armedIndex", number(state.armedIndex())},
        {"armedAt", state.armedAt()},
        {"armedReady", state.armedReady()},
        {"base", out(state.base())},
        {"cover", out(state.cover())},
        {"livePlaying", state.livePlaying()},
        {"mode", modeName(state.mode())},
        {"muted", state.muted()},
        {"editUnlocked", state.editUnlocked()},
        {"pending", state.pending() ? out(*state.pending()) : QJsonValue()},
    };
}

// Numbers as doubles, as the vectors are written.
bool same(const QJsonValue &a, const QJsonValue &b)
{
    if (a.isDouble() && b.isDouble())
        return a.toDouble() == b.toDouble();
    if (a.isArray() && b.isArray()) {
        const QJsonArray x = a.toArray();
        const QJsonArray y = b.toArray();
        if (x.size() != y.size())
            return false;
        for (qsizetype i = 0; i < x.size(); ++i) {
            if (!same(x[i], y[i]))
                return false;
        }
        return true;
    }
    if (a.isObject() && b.isObject()) {
        const QJsonObject x = a.toObject();
        const QJsonObject y = b.toObject();
        if (x.keys() != y.keys())
            return false;
        for (const QString &key : x.keys()) {
            if (!same(x[key], y[key]))
                return false;
        }
        return true;
    }
    return a == b;
}

QString flat(const QJsonValue &value)
{
    return QString::fromUtf8(QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact));
}

const QStringList &editorSteps()
{
    static const QStringList steps = {"applyEdit", "cancelPending", "unlockEditing", "lockEditing"};
    return steps;
}

// A step as the operator or the engine makes it: a key where the map has one, else a click or an event.
bool deliver(Rig &rig, const QString &name, const QJsonValue &payload)
{
    AppModel &model = *rig.model;
    if (name == QLatin1String("replaceCues")) {
        model.replaceCues(cues(payload));
        return true;
    }
    if (editorSteps().contains(name))
        return false;
    const Command sent = command(name, payload);
    switch (sent.kind) {
    case Command::Kind::armedReady:
        model.armedReady(sent.slot, sent.file, sent.seconds);
        return true;
    case Command::Kind::liveEnded:
        model.liveEnded(sent.slot);
        return true;
    case Command::Kind::arm:
        model.armIndex(int(sent.number));
        return true;
    case Command::Kind::parkArmedAt:
        model.parkAt(sent.seconds);
        return true;
    case Command::Kind::requestMode:
        model.requestMode(sent.mode);
        return true;
    case Command::Kind::confirmQuitByClick:
        model.confirmQuitByClick();
        return true;
    case Command::Kind::requestQuit:
        model.keyPress(press("Ctrl+Q"));
        return true;
    default:
        break;
    }
    const std::vector<KeyChord> chords = model.keyMap().chords(KeyAction::of(sent));
    if (chords.empty())
        model.send(sent);
    else
        model.keyPress(press(chords.front().name()));
    return true;
}
} // namespace

void TestApp::versionPrintsAppEnvNameAndVersionFile()
{
    const QString version = readRepoFile("VERSION").trimmed();
    const QString key = "APP_NAME=";
    QString name;
    for (const QString &line : readRepoFile("app.env").split('\n')) {
        if (line.startsWith(key))
            name = line.mid(key.size());
    }
    QVERIFY(!version.isEmpty());
    QVERIFY(!name.isEmpty());

    QProcess app;
    app.start(SUBITO_APP, {"--version"});
    // A GUI start would never finish on its own.
    QVERIFY(app.waitForFinished(10000));
    QCOMPARE(app.exitStatus(), QProcess::NormalExit);
    QCOMPARE(app.exitCode(), 0);
    QCOMPARE(QString::fromUtf8(app.readAllStandardOutput()), name + ' ' + version + '\n');
}

// The owner follows HARDWARE-RUN-1.md while the app shows its own steps: both must name the same ones.
void TestApp::drillListMatchesTheHardwareRunSteps()
{
    QProcess app;
    app.start(SUBITO_APP, {"--drill", "--list"});
    QVERIFY(app.waitForFinished(10000));
    QCOMPARE(app.exitCode(), 0);
    const QStringList lines = QString::fromUtf8(app.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
    static const QRegularExpression step("^(\\d+)\\. ([a-z0-9-]+): (.+) \\| (.+)$");
    QStringList listed;
    for (int i = 0; i < lines.size(); ++i) {
        const QRegularExpressionMatch match = step.match(lines.at(i));
        QVERIFY2(match.hasMatch(), qPrintable(lines.at(i)));
        QCOMPARE(match.captured(1).toInt(), i + 1);
        listed << match.captured(1) + ". " + match.captured(3);
    }
    QVERIFY(lines.size() >= 10);

    static const QRegularExpression heading("^### (\\d+\\. .+)$", QRegularExpression::MultilineOption);
    QStringList documented;
    for (const QRegularExpressionMatch &match : heading.globalMatch(readRepoFile("windows/HARDWARE-RUN-1.md")))
        documented << match.captured(1);
    QCOMPARE(documented, listed);
}

// The test holds the instance, so the real app is the second launch: it exits before any window or file.
void TestApp::secondInstanceExits()
{
    QVERIFY(Platform::claimInstance(AppInfo::bundleId));
    QProcess app;
    app.start(SUBITO_APP, {});
    QVERIFY(app.waitForFinished(10000));
    QCOMPARE(app.exitStatus(), QProcess::NormalExit);
    QCOMPARE(app.exitCode(), 0);
    QCOMPARE(QString::fromUtf8(app.readAllStandardOutput()),
             QString("%1 is already running, brought it to the front\n").arg(AppInfo::name));
}

// Each key of the default map, pressed on a Windows keyboard, sends what ShowState gives the Mac app for it.
void TestApp::everyDefaultKeyDoesWhatTheMacAppDoes()
{
    const std::vector<Cue> show = cues(QJsonArray{
        QJsonObject{{"type", "clip"}, {"file", "$ROOT/m0/01_a.mp4"}, {"movie", 0}, {"plannedEnd", 30}},
        QJsonObject{{"type", "clip"}, {"file", "$ROOT/m0/02_b.mp4"}, {"movie", 0}, {"plannedEnd", 20}},
        QJsonObject{{"type", "clip"}, {"file", "$ROOT/m0/03_c.mp4"}, {"movie", 0}},
        QJsonObject{{"type", "black"}},
        QJsonObject{{"type", "logo"}, {"logo", 1}},
    });
    const KeyMap &map = KeyMap::standard();
    int pressed = 0;
    for (const KeyAction &action : map.actions()) {
        for (const KeyChord &chord : map.chords(action)) {
            Rig rig;
            ShowState oracle;
            // Clip 2 live and playing at 10 s, clip 3 armed and ready.
            oracle.replaceCues(show);
            rig.model->replaceCues(show);
            for (const auto &[slot, file] : {std::pair{Slot::a, show[0].url}, std::pair{Slot::b, show[1].url}}) {
                oracle.handle(Command::armedReady(slot, file, 60), 0);
                rig.model->armedReady(slot, file, 60);
                oracle.handle({Command::Kind::go}, 0);
                rig.model->send({Command::Kind::go});
            }
            oracle.handle(Command::armedReady(Slot::a, show[2].url, 60), 0);
            rig.model->armedReady(Slot::a, show[2].url, 60);
            rig.player.live = PlayTime{10, 60};
            rig.player.take();

            QVERIFY(rig.model->keyPress(press(chord.name())));
            const std::optional<LastKey> last = rig.model->lastKey();
            QVERIFY2(last && last->chord == chord, qPrintable(chord.name()));
            const Effects effects = rig.player.take();
            if (action.kind == KeyAction::Kind::toggleAdvanced) {
                QCOMPARE(last->result.kind, KeyResult::Kind::advanced);
                QVERIFY(effects.empty());
            } else {
                QVERIFY2(last->result == (KeyResult{KeyResult::Kind::command, action.command}),
                         qPrintable(chord.name()));
                const Effects expected = oracle.handle(action.command, 0, 10);
                QVERIFY2(same(out(effects), out(expected)),
                         qPrintable(chord.name() + ": " + flat(out(effects)) + " instead of " + flat(out(expected))));
            }
            ++pressed;
        }
    }
    QCOMPARE(pressed, 37);
}

void TestApp::showStateVectorsReplayThroughKeys_data()
{
    QTest::addColumn<QJsonObject>("entry");
    const QJsonArray cases = vectorCases("showstate");
    QVERIFY(!cases.isEmpty());
    for (const QJsonValue &value : cases) {
        const QJsonObject entry = value.toObject();
        QTest::newRow(qPrintable(entry["name"].toString())) << entry;
    }
}

// Vector steps through the model, by key where the default map has one: the same effects, step by step.
void TestApp::showStateVectorsReplayThroughKeys()
{
    QFETCH(QJsonObject, entry);
    const QJsonObject input = entry["input"].toObject();
    if (input.contains("fadesCover") || input.contains("cues"))
        QSKIP("no model steps: fadesCover, or a ShowState built from cues without arming");
    for (const QJsonValue &step : input["steps"].toArray()) {
        const QString name = tagged(step.toObject()["command"]).first;
        if (editorSteps().contains(name))
            QSKIP(qPrintable(name + " belongs to the editor (W5) or to ShowState alone"));
    }
    Rig rig;
    if (input.contains("mode"))
        rig.model->restoreMode(modeNamed(input["mode"].toString()).value_or(Mode::rehearsal));
    const QJsonArray steps = input["steps"].toArray();
    const QJsonArray expected = entry["expected"].toObject()["steps"].toArray();
    QCOMPARE(expected.size(), steps.size());
    for (qsizetype index = 0; index < steps.size(); ++index) {
        const QJsonObject step = steps[index].toObject();
        rig.now = step["at"].toDouble();
        rig.player.live = step.contains("livePosition") ? std::optional(PlayTime{step["livePosition"].toDouble(), 1000})
                                                        : std::nullopt;
        const auto [name, payload] = tagged(step["command"]);
        QJsonArray computed;
        if (name == QLatin1String("activePending")) {
            rig.model->tick();
            const std::optional<Notice> pending = rig.model->pending();
            computed.append(QJsonObject{{"activePending", pending ? out(*pending) : QJsonValue()}});
        } else {
            QVERIFY(deliver(rig, name, payload));
            computed = out(rig.player.take());
        }
        QVERIFY2(
            same(computed, expected[index]),
            qPrintable(
                QString("step %1 (%2): %3 instead of %4").arg(index).arg(name, flat(computed), flat(expected[index]))));
    }
    const QJsonValue final = entry["expected"].toObject()["final"];
    QVERIFY2(same(snapshot(rig.model->state()), final),
             qPrintable("final state " + flat(snapshot(rig.model->state())) + " instead of " + flat(final)));
}

void TestApp::altIsOptAndCtrlIsCtrlOrCmd()
{
    Rig rig(R"({"format": 1, "keys": {"Enter": "go", "Cmd+X": "black", "Ctrl+Y": "logo1", "Opt+Left": "park:-5",
        "Opt+Shift+Right": "park:30", "Ctrl+Opt+D": "advanced"}})");
    AppModel &model = *rig.model;
    const auto result = [&](const QString &name) {
        model.keyPress(press(name));
        return model.lastKey()->result;
    };
    QCOMPARE(result("Alt+Left"), (KeyResult{KeyResult::Kind::command, Command::parkArmed(-5)}));
    QCOMPARE(result("Alt+Shift+Right"), (KeyResult{KeyResult::Kind::command, Command::parkArmed(30)}));
    QCOMPARE(result("Ctrl+Alt+D").kind, KeyResult::Kind::advanced);
    // keymap.json from a Mac: Cmd+X is Ctrl+X here, and a chord written with Ctrl stays Ctrl.
    QCOMPARE(result("Ctrl+X"), (KeyResult{KeyResult::Kind::command, Command::toggleCover(Cover::black())}));
    QCOMPARE(result("Ctrl+Y"), (KeyResult{KeyResult::Kind::command, Command::toggleCover(Cover::logo(1))}));
    QCOMPARE(model.lastKey()->chord.label(Lang::en), QString("Ctrl+Y"));
    // A stray Alt still reaches the plain key, as Option does on the Mac.
    QCOMPARE(result("Alt+Enter"), (KeyResult{KeyResult::Kind::command, {Command::Kind::go}}));
    QCOMPARE(result("X").kind, KeyResult::Kind::nothing);
}

// AltGr types characters on a Hungarian keyboard; it is never a show key.
void TestApp::altGrNeverMatches()
{
    Rig rig;
    KeyPress altGrB = press("Ctrl+Opt+B");
    altGrB.altGr = true;
    QVERIFY(!KeyInput::chord(altGrB));
    QVERIFY(rig.model->keyPress(altGrB));
    QVERIFY(!rig.model->lastKey());
    QVERIFY(rig.player.take().empty());
    rig.model->keyPress(press("B"));
    QCOMPARE(rig.model->lastKey()->result, (KeyResult{KeyResult::Kind::command, Command::toggleCover(Cover::black())}));
}

// Win+B, Win+Space and the like are Windows shortcuts: the plain key never reaches the projector.
void TestApp::winKeyNeverMatches()
{
    Rig rig;
    rig.model->replaceCues(cues(QJsonArray{QJsonObject{{"type", "black"}}, QJsonObject{{"type", "black"}}}));
    rig.player.take();
    for (const QString &name : {"B", "Space", "M", "Left", "1", "Num1", "Enter", "Shift+L"}) {
        KeyPress withWin = press(name);
        withWin.modifiers |= Qt::MetaModifier;
        QVERIFY2(!KeyInput::chord(withWin), qPrintable(name));
        QVERIFY(rig.model->keyPress(withWin));
        QVERIFY2(rig.player.take().empty(), qPrintable(name));
    }
    QVERIFY(!rig.model->lastKey());
    rig.model->keyPress(press("B"));
    QCOMPARE(rig.model->lastKey()->result, (KeyResult{KeyResult::Kind::command, Command::toggleCover(Cover::black())}));
}

void TestApp::keypadKeysByScanCodeWithNumLockOff()
{
    const auto name = [](int key, quint32 scanCode) {
        KeyPress numLockOff;
        numLockOff.key = key;
        numLockOff.scanCode = scanCode;
        const std::optional<KeyChord> chord = KeyInput::chord(numLockOff);
        return chord ? chord->name() : QString();
    };
    // NumLock off: the numpad sends End, Down, PageDown, Left, Clear and Right with its own scan codes.
    QCOMPARE(name(Qt::Key_End, 0x4F), QString("Num1"));
    QCOMPARE(name(Qt::Key_Down, 0x50), QString("Num2"));
    QCOMPARE(name(Qt::Key_PageDown, 0x51), QString("Num3"));
    QCOMPARE(name(Qt::Key_Left, 0x4B), QString("Num4"));
    QCOMPARE(name(Qt::Key_Clear, 0x4C), QString("Num5"));
    QCOMPARE(name(Qt::Key_Right, 0x4D), QString("Num6"));
    // The dedicated keys are extended.
    QCOMPARE(name(Qt::Key_End, 0x14F), QString("End"));
    QCOMPARE(name(Qt::Key_Left, 0x14B), QString("Left"));
    QCOMPARE(name(Qt::Key_Enter, 0x11C), QString("KeypadEnter"));
    QCOMPARE(name(Qt::Key_Return, 0x1C), QString("Enter"));

    Rig rig;
    KeyPress slotOne;
    slotOne.key = Qt::Key_End;
    slotOne.scanCode = 0x4F;
    rig.model->keyPress(slotOne);
    QCOMPARE(rig.model->lastKey()->result, (KeyResult{KeyResult::Kind::command, Command::toggleCover(Cover::logo(3))}));
    // Keypad digits never arm; the top-row digit does.
    rig.model->keyPress(press("Num1"));
    QCOMPARE(rig.model->lastKey()->result.command, Command::toggleCover(Cover::logo(3)));
    rig.model->keyPress(press("1"));
    QCOMPARE(rig.model->lastKey()->result.command, Command::armNumber(1));
    // Shift+1 reads "1" on any layout, and a digit with a modifier never arms.
    rig.model->keyPress(press("Shift+1"));
    QCOMPARE(rig.model->lastKey()->chord.name(), QString("Shift+1"));
    QCOMPARE(rig.model->lastKey()->result.kind, KeyResult::Kind::nothing);
}

void TestApp::heldKeysAndAltF4AreLeftAlone()
{
    Rig rig;
    rig.model->replaceCues(cues(QJsonArray{QJsonObject{{"type", "black"}}, QJsonObject{{"type", "black"}}}));
    rig.player.take();
    KeyPress held = press("Enter");
    held.repeat = true;
    QVERIFY(rig.model->keyPress(held));
    QVERIFY(rig.player.take().empty());
    QVERIFY(!rig.model->lastKey());
    // Windows closes the window on Alt+F4, which then asks like Ctrl+Q: the key itself must not be taken.
    QVERIFY(!rig.model->keyPress(press("Alt+F4")));
    QVERIFY(rig.player.take().empty());
    QCOMPARE(rig.model->lastKey()->result, (KeyResult{KeyResult::Kind::command, {Command::Kind::requestQuit}}));
}

void TestApp::chordsThatCollideOnWindowsAreABrokenMap()
{
    Rig rig(R"({"format": 1, "keys": {"Enter": "go", "Cmd+X": "black", "Ctrl+X": "logo1"}})");
    AppModel &model = *rig.model;
    QCOMPARE(model.problems().size(), size_t(1));
    QCOMPARE(model.problems().front().kind, Problem::Kind::keyCollision);
    QVERIFY(model.keyMap() == KeyMap::standard());
    model.setLang(Lang::en);
    QCOMPARE(model.texts().problem(model.problems().front()),
             QString("The key map is broken, the default keys work: Cmd+X and Ctrl+X are the same key on Windows"));
    // Back on the default keys: Ctrl+X does nothing.
    model.keyPress(press("Ctrl+X"));
    QCOMPARE(model.lastKey()->result.kind, KeyResult::Kind::nothing);
    QVERIFY(!KeyInput::collision(KeyMap::standard()));
}

void TestApp::labelsNameAltAndCtrl()
{
    using M = Modifier;
    QCOMPARE(KeyChord("D", M::control | M::option).label(Lang::en), QString("Ctrl+Alt+D"));
    QCOMPARE(KeyChord("X", M::command).label(Lang::hu), QString("Ctrl+X"));
    QCOMPARE(KeyChord("Left", M::option | M::shift).label(Lang::hu), QString("Alt+Shift+←"));
    QCOMPARE(KeyChord("Space").label(Lang::hu), QString("Szóköz"));
    QCOMPARE(KeyChord("Space").label(Lang::en), QString("Space"));
    QCOMPARE(KeyChord("Num1").label(Lang::hu), QString("Num 1"));
    QCOMPARE(KeyChord("Num1").label(Lang::en), QString("Keypad 1"));
    QCOMPARE(KeyChord("KeypadEnter").label(Lang::hu), QString("Num Enter"));
    QCOMPARE(KeyChord("KeypadMinus").label(Lang::en), QString("Keypad -"));
    QCOMPARE(KeyChord("Escape").label(Lang::en), QString("Esc"));
    // The Mac's delete key is backspace here.
    QCOMPARE(KeyChord("Delete").label(Lang::hu), QString("Backspace"));
}

void TestApp::defaultKeyMapIsWrittenOnceAndV02Upgraded()
{
    QTemporaryDir folder;
    const QString path = folder.filePath("Subito/keymap.json");
    const auto content = [&] {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const auto write = [&](const QByteArray &bytes) {
        QFile file(path);
        if (file.open(QIODevice::WriteOnly))
            file.write(bytes);
    };
    QVERIFY(KeyMap::installDefault(path));
    QCOMPARE(content(), QByteArray(KeyMap::defaultJSON) + '\n');
    QVERIFY(!KeyMap::installDefault(path));

    // The v0.2 default had no slot keys: in any key order or spacing it gets the current default.
    QJsonObject v02 = QJsonDocument::fromJson(KeyMap::defaultJSON).object();
    QJsonObject keys = v02["keys"].toObject();
    for (int slot = 1; slot <= slotCount; ++slot)
        keys.remove("Num" + QString::number(slot));
    v02["keys"] = keys;
    write(QJsonDocument(v02).toJson(QJsonDocument::Compact));
    QVERIFY(KeyMap::installDefault(path));
    QCOMPARE(content(), QByteArray(KeyMap::defaultJSON) + '\n');

    // Anything else is the owner's, broken files included.
    for (const QByteArray &owned :
         {QByteArray(R"({"format": 1, "keys": {"Enter": "go"}})"), QByteArray("{ not json")}) {
        write(owned);
        QVERIFY(!KeyMap::installDefault(path));
        QCOMPARE(content(), owned);
    }
}

// A stray press never blacks out the show: nothing reaches the projector and the status line says why.
void TestApp::refusedCoverPressShowsItsNotice()
{
    Rig rig({}, R"({"format": 1, "logos": ["/gone/logo1.png"], "slots": []})");
    AppModel &model = *rig.model;
    rig.player.broken = {1};
    model.replaceCues(cues(QJsonArray{QJsonObject{{"type", "black"}}}));
    model.loopFailed();
    rig.player.take();
    QVERIFY(model.showablePictures().empty());

    // M asks for a second press; the refused L still cancels that, as any press does.
    model.keyPress(press("M"));
    QVERIFY(model.state().pending());
    model.keyPress(press("L"));
    QVERIFY(!model.state().pending());
    QCOMPARE(out(rig.player.take()), out(Effects{Effect::showNotice({Notice::Kind::confirmUnmute})}));
    QVERIFY(!model.state().cover());
    QCOMPARE(model.status().size(), size_t(1));
    QCOMPARE(model.status().front().text, QString("Logó 1 nem tölthető be: logo1.png"));
    // Slot 3 is picture 5, which the default set leaves empty.
    model.keyPress(press("Num3"));
    QVERIFY(rig.player.take().empty());
    model.setLang(Lang::en);
    QCOMPARE(model.status().front().text, QString("Slot 3 is empty"));
    // Taking a cover off always works; B is never refused.
    model.keyPress(press("B"));
    QCOMPARE(out(rig.player.take()), out(Effects{Effect::setCover(Cover::black())}));
}

// Rehearsal Left past 0:00 needs the live clip's position, which the model reads from the player.
void TestApp::seekBackReadsTheLivePosition()
{
    Rig rig;
    AppModel &model = *rig.model;
    const std::vector<Cue> show = cues(QJsonArray{
        QJsonObject{{"type", "clip"}, {"file", "$ROOT/m0/01_a.mp4"}, {"movie", 0}, {"plannedEnd", 30}},
        QJsonObject{{"type", "clip"}, {"file", "$ROOT/m0/02_b.mp4"}, {"movie", 0}, {"plannedEnd", 20}},
    });
    model.replaceCues(show);
    model.armedReady(Slot::a, show[0].url, 40);
    model.keyPress(press("Enter"));
    model.armedReady(Slot::b, show[1].url, 40);
    model.keyPress(press("Enter"));
    rig.player.take();

    // No time known yet: only a seek.
    model.keyPress(press("Left"));
    QCOMPARE(out(rig.player.take()), out(Effects{Effect::seekBy(Slot::b, -5)}));
    // At 2 s, 5 s back lands 3 s before clip 1's planned end, armed in the free player.
    rig.player.live = PlayTime{2, 40};
    model.keyPress(press("Left"));
    QCOMPARE(out(rig.player.take()), out(Effects{Effect::load(Slot::a, show[0].url, 0)}));
    model.armedReady(Slot::a, show[0].url, 40);
    QCOMPARE(out(rig.player.take()), out(Effects{Effect::seekTo(Slot::a, 27)}));
    model.armedReady(Slot::a, show[0].url, 40);
    QCOMPARE(out(rig.player.take()), out(Effects{Effect::show(Base::clip(Slot::a)), Effect::play(Slot::a),
                                                 Effect::pause(Slot::b), Effect::load(Slot::b, show[1].url, 0)}));
    QCOMPARE(model.state().liveIndex(), std::optional<int>(0));
}

void TestApp::quitNeedsTwoPressesAndConcertAClick()
{
    Rig rehearsal;
    QSignalSpy quit(rehearsal.model.get(), &AppModel::quit);
    rehearsal.model->keyPress(press("Ctrl+Q"));
    QVERIFY(quit.isEmpty());
    QCOMPARE(rehearsal.model->banner()->kind, Banner::Kind::confirm);
    // The close button or Alt+F4 is the second press.
    rehearsal.now = 2;
    rehearsal.model->requestQuitFromSystem("close");
    QCOMPARE(quit.size(), 1);
    QVERIFY(rehearsal.model->quitConfirmed());

    Rig concert;
    concert.model->restoreMode(Mode::concert);
    QSignalSpy ended(concert.model.get(), &AppModel::quit);
    concert.model->keyPress(press("Ctrl+Q"));
    concert.model->keyPress(press("Ctrl+Q"));
    QVERIFY(ended.isEmpty());
    const std::optional<Banner> banner = concert.model->banner();
    QVERIFY(banner && banner->notice.kind == Notice::Kind::confirmQuitClick);
    concert.now = 4;
    concert.model->confirmQuitByClick();
    QCOMPARE(ended.size(), 1);
}

// Refused even right after Alt+F4 or a close click, and never counted as a press: the operator's next key still quits.
void TestApp::logoutAndShutdownNeverQuit()
{
    Rig rehearsal;
    AppModel &model = *rehearsal.model;
    QSignalSpy quit(&model, &AppModel::quit);
    QVERIFY(!model.allowsSessionEnd());
    model.requestQuitFromSystem("close");
    QVERIFY(!model.allowsSessionEnd());
    QVERIFY(!model.allowsSessionEnd());
    QVERIFY(quit.isEmpty());
    QCOMPARE(model.pending(), std::optional<Notice>(Notice{Notice::Kind::confirmQuit}));
    rehearsal.now = 1;
    model.keyPress(press("Ctrl+Q"));
    QCOMPARE(quit.size(), 1);
    // The operator quit; the app is ending, so Windows may go on.
    QVERIFY(model.allowsSessionEnd());

    Rig concert;
    concert.model->restoreMode(Mode::concert);
    QSignalSpy ended(concert.model.get(), &AppModel::quit);
    concert.model->keyPress(press("Ctrl+Q"));
    concert.model->keyPress(press("Ctrl+Q"));
    QVERIFY(!concert.model->allowsSessionEnd());
    QVERIFY(ended.isEmpty());
    concert.model->confirmQuitByClick();
    QCOMPARE(ended.size(), 1);
}

// The saved pick's display is unplugged, so the output went to another one: Automatic still clears the pick.
void TestApp::automaticClearsAPickWhoseDisplayIsGone()
{
    Rig rig;
    AppModel &model = *rig.model;
    rig.settings->setOutputIdentity("EDID 7");
    QSignalSpy picked(&model, &AppModel::outputPicked);
    model.outputChanged({true, "TV", 60, false}, {{2, "TV", "EDID 2", false}}, 2);
    QVERIFY(!model.automaticOutput());
    model.pickOutput(OutputChoice{});
    QCOMPARE(model.banner()->kind, Banner::Kind::confirmOutput);
    rig.now = 1;
    model.pickOutput(OutputChoice{});
    QCOMPARE(picked.size(), 1);
    QCOMPARE(rig.settings->outputIdentity(), QString());
    QVERIFY(model.automaticOutput());
    QCOMPARE(Settings(rig.folder.path()).outputIdentity(), QString());
    // Already automatic: nothing to confirm.
    model.pickOutput(OutputChoice{});
    QVERIFY(!model.banner());

    // Picking the attached display saves it; picking it again asks nothing.
    model.pickOutput(OutputChoice{2});
    rig.now = 2;
    model.pickOutput(OutputChoice{2});
    QCOMPARE(picked.size(), 2);
    QCOMPARE(Settings(rig.folder.path()).outputIdentity(), QString("EDID 2"));
    model.outputChanged({true, "TV", 60, false}, {{2, "TV", "EDID 2", true}}, 2);
    model.pickOutput(OutputChoice{2});
    QVERIFY(!model.banner());
}

void TestApp::focusLostBannerComesFirst()
{
    Rig rig;
    AppModel &model = *rig.model;
    model.outputChanged({}, {}, std::nullopt);
    QCOMPARE(model.banner()->kind, Banner::Kind::noProjector);
    model.keyPress(press("M"));
    QCOMPARE(model.banner()->kind, Banner::Kind::confirm);
    model.setFocusLost(true);
    QCOMPARE(model.banner()->kind, Banner::Kind::focusLost);
    model.setFocusLost(false);
    rig.now = 3;
    model.tick();
    QCOMPARE(model.banner()->kind, Banner::Kind::noProjector);
    model.outputChanged({true, "TV", 60, false}, {}, 2);
    QVERIFY(!model.banner());
}

void TestApp::breakCountdownCountsDownToNothing()
{
    const BreakItem item{20, true, std::nullopt};
    QCOMPARE(breakCountdown(item, 100, 100), std::optional<QString>("20:00"));
    QCOMPARE(breakCountdown(item, 100, 100 + 19 * 60 + 59.5), std::optional<QString>("00:01"));
    QCOMPARE(breakCountdown(item, 100, 100 + 20 * 60), std::nullopt);
    QCOMPARE(breakCountdown({20, false, std::nullopt}, 100, 100), std::nullopt);
}

// Fake screens: a mirror shows the same desktop rectangle, and a saved pick is named by its identity.
void TestApp::rolesFromScreensMatchTheVectors()
{
    const QJsonArray cases = vectorCases("displayroles");
    QVERIFY(!cases.isEmpty());
    for (const QJsonValue &value : cases) {
        const QJsonObject entry = value.toObject();
        const QJsonArray rows = entry["input"].toObject()["roles"].toArray();
        const QJsonArray expected = entry["expected"].toArray();
        for (qsizetype index = 0; index < rows.size(); ++index) {
            const QJsonObject row = rows[index].toObject();
            std::vector<Screen> screens;
            for (const QJsonValue &display : row["displays"].toArray()) {
                const QJsonObject fields = display.toObject();
                const auto id = quint32(fields["id"].toInteger());
                const auto shows = quint32(fields["mirrorOf"].toInteger(id));
                screens.push_back({id, QString("EDID %1").arg(id), QString("Display %1").arg(id),
                                   QRect(int(shows) * 4000, 0, 1920, 1080), fields["builtIn"].toBool(),
                                   fields["active"].toBool(true)});
            }
            const QString saved =
                row.contains("preferred") ? QString("EDID %1").arg(row["preferred"].toInteger()) : QString();
            const DisplayRoles roles = Displays::roles(screens, quint32(row["main"].toInteger()), saved);
            QJsonArray candidates;
            for (const quint32 candidate : roles.candidates)
                candidates.append(qint64(candidate));
            const auto number = [](const std::optional<quint32> &id) {
                return id ? QJsonValue(qint64(*id)) : QJsonValue();
            };
            const QJsonObject computed{{"control", qint64(roles.control)},
                                       {"candidates", candidates},
                                       {"output", number(roles.output)},
                                       {"mirror", number(roles.mirror)}};
            QVERIFY2(same(computed, expected[index]), qPrintable(entry["name"].toString() + ": " + flat(computed) +
                                                                 " instead of " + flat(expected[index])));
        }
    }
}

QTEST_GUILESS_MAIN(TestApp)
#include "tst_app.moc"
