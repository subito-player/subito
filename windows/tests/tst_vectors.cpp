#include "keymap.h"
#include "paths.h"
#include "showloader.h"
#include "showstate.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

// Replays Tests/vectors against the C++ core, as Tests/CueCoreTests/VectorTests.swift does against CueCore.
class TestVectors : public QObject
{
    Q_OBJECT

private slots:
    void replays_data();
    void replays();
};

struct InputError
{
    QString description;
};

static const QString root = QStringLiteral("/vectors");

// --- Inputs as people write them (VectorInput) ---

namespace in {

static std::optional<QJsonValue> present(const QJsonValue &value)
{
    return value.isNull() || value.isUndefined() ? std::nullopt : std::optional(value);
}

static QJsonObject object(const QJsonValue &value, const QString &what)
{
    if (!value.isObject())
        throw InputError{what + ": no object"};
    return value.toObject();
}

static QJsonArray array(const QJsonValue &value, const QString &what)
{
    if (!value.isArray())
        throw InputError{what + ": no array"};
    return value.toArray();
}

static QString string(const QJsonValue &value, const QString &what)
{
    if (!value.isString())
        throw InputError{what + ": no string"};
    return value.toString();
}

static double number(const QJsonValue &value, const QString &what)
{
    if (!value.isDouble())
        throw InputError{what + ": no number"};
    return value.toDouble();
}

static qint64 integer(const QJsonValue &value, const QString &what)
{
    if (!value.isDouble() || value.toInteger(0) != value.toInteger(1))
        throw InputError{what + ": no integer"};
    return value.toInteger();
}

static bool boolean(const QJsonValue &value, const QString &what)
{
    if (!value.isBool())
        throw InputError{what + ": no boolean"};
    return value.toBool();
}

// "go" or { "seekLive": -5 }.
static std::pair<QString, QJsonValue> tagged(const QJsonValue &value, const QString &what)
{
    if (value.isString())
        return {value.toString(), QJsonValue()};
    if (value.isObject() && value.toObject().size() == 1) {
        const QJsonObject object = value.toObject();
        return {object.begin().key(), object.begin().value()};
    }
    throw InputError{what + ": neither a name nor an object with one key"};
}

static QString url(const QJsonValue &value)
{
    const QString path = string(value, "file");
    if (!path.startsWith(QLatin1String("$ROOT/")))
        throw InputError{path + ": not under $ROOT"};
    return root + path.mid(5);
}

static Slot slot(const QJsonValue &value)
{
    if (value == QJsonValue("a"))
        return Slot::a;
    if (value == QJsonValue("b"))
        return Slot::b;
    throw InputError{R"(slot: not "a" or "b")"};
}

static Mode mode(const QJsonValue &value)
{
    if (const auto mode = modeNamed(value.toString()); value.isString() && mode)
        return *mode;
    throw InputError{R"(mode: not "rehearsal" or "concert")"};
}

static std::optional<Cover> cover(const QJsonValue &value)
{
    if (!present(value))
        return std::nullopt;
    const auto [tag, payload] = tagged(value, "cover");
    if (tag == QLatin1String("black"))
        return Cover::black();
    if (tag == QLatin1String("logo"))
        return Cover::logo(integer(payload, "logo"));
    throw InputError{"cover: unknown \"" + tag + '"'};
}

static Cue cue(const QJsonValue &value)
{
    const QJsonObject fields = object(value, "cue");
    Cue cue;
    if (const auto movie = present(fields["movie"]))
        cue.movieIndex = int(integer(*movie, "movie"));
    const QString type = string(fields["type"], "cue type");
    if (type == QLatin1String("clip")) {
        cue.kind = Cue::Kind::clip;
        cue.url = url(fields["file"]);
        cue.clip.file = paths::fileName(cue.url);
        if (const auto number = present(fields["number"]))
            cue.clip.number = integer(*number, "number");
        if (const auto end = present(fields["plannedEnd"]))
            cue.clip.plannedEndS = number(*end, "plannedEnd");
    } else if (type == QLatin1String("black")) {
        cue.kind = Cue::Kind::black;
    } else if (type == QLatin1String("logo")) {
        cue.kind = Cue::Kind::logo;
        cue.logo = integer(fields["logo"], "logo");
    } else if (type == QLatin1String("break")) {
        cue.kind = Cue::Kind::breakScreen;
        cue.item.minutes = number(fields["minutes"], "minutes");
        if (const auto countdown = present(fields["countdown"]))
            cue.item.countdown = boolean(*countdown, "countdown");
        if (const auto text = present(fields["text"]))
            cue.item.text = string(*text, "text");
    } else {
        throw InputError{"cue type \"" + type + "\" unknown"};
    }
    return cue;
}

static std::vector<Cue> cues(const QJsonValue &value)
{
    std::vector<Cue> list;
    for (const QJsonValue &entry : array(value, "cues"))
        list.push_back(cue(entry));
    return list;
}

static Command command(const QJsonValue &value)
{
    const auto [tag, payload] = tagged(value, "command");
    static const QHash<QString, Command::Kind> plain = {
        {"go", Command::Kind::go},
        {"playPause", Command::Kind::playPause},
        {"restartLive", Command::Kind::restartLive},
        {"armNext", Command::Kind::armNext},
        {"armPrevious", Command::Kind::armPrevious},
        {"toggleMute", Command::Kind::toggleMute},
        {"unlockEditing", Command::Kind::unlockEditing},
        {"lockEditing", Command::Kind::lockEditing},
        {"requestQuit", Command::Kind::requestQuit},
        {"confirmQuitByClick", Command::Kind::confirmQuitByClick},
    };
    if (plain.contains(tag))
        return {plain.value(tag)};
    if (tag == QLatin1String("toggleCover")) {
        const auto covered = cover(payload);
        if (!covered)
            throw InputError{"toggleCover: no cover"};
        return Command::toggleCover(*covered);
    }
    if (tag == QLatin1String("seekLive"))
        return Command::seekLive(number(payload, tag));
    if (tag == QLatin1String("parkArmed"))
        return Command::parkArmed(number(payload, tag));
    if (tag == QLatin1String("parkArmedAt"))
        return Command::parkArmedAt(number(payload, tag));
    if (tag == QLatin1String("armNumber"))
        return Command::armNumber(integer(payload, tag));
    if (tag == QLatin1String("arm"))
        return Command::arm(integer(payload, tag));
    if (tag == QLatin1String("requestMode"))
        return Command::requestMode(mode(payload));
    if (tag == QLatin1String("armedReady")) {
        const QJsonObject fields = object(payload, tag);
        return Command::armedReady(slot(fields["slot"]), url(fields["file"]), number(fields["duration"], "duration"));
    }
    if (tag == QLatin1String("liveEnded"))
        return Command::liveEnded(slot(payload));
    throw InputError{"command \"" + tag + "\" unknown"};
}

} // namespace in

// --- What the core computed, in the vector form (VectorOutput) ---

namespace out {

template <typename T> static QJsonValue orNull(const std::optional<T> &value)
{
    return value ? QJsonValue(*value) : QJsonValue();
}

// NFC, as the show files are, so both sides compare the same form whatever their file APIs return.
static QJsonValue path(const QString &file)
{
    const QString path = file.normalized(QString::NormalizationForm_C);
    return path.startsWith(root + '/') ? "$ROOT" + path.mid(root.size()) : path;
}

static QJsonValue slot(Slot slot)
{
    return slot == Slot::a ? "a" : "b";
}

static QJsonValue cover(const std::optional<Cover> &cover)
{
    if (!cover)
        return QJsonValue();
    if (cover->kind == Cover::Kind::black)
        return "black";
    return QJsonObject{{"logo", cover->number}};
}

static QJsonObject breakItem(const BreakItem &item)
{
    return {{"minutes", item.minutes}, {"countdown", item.countdown}, {"text", orNull(item.text)}};
}

static QJsonValue base(const Base &base)
{
    switch (base.kind) {
    case Base::Kind::black:
        return "black";
    case Base::Kind::logo:
        return QJsonObject{{"logo", base.number}};
    case Base::Kind::breakScreen: {
        QJsonObject fields = breakItem(base.item);
        fields["startedAt"] = base.startedAt;
        return QJsonObject{{"break", fields}};
    }
    case Base::Kind::clip:
        break;
    }
    return QJsonObject{{"clip", slot(base.slot)}};
}

static QJsonValue notice(const Notice &notice)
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

static QJsonValue effect(const Effect &effect)
{
    switch (effect.kind) {
    case Effect::Kind::load:
        return QJsonObject{
            {"load", QJsonObject{{"slot", slot(effect.slot)}, {"file", path(effect.file)}, {"at", effect.time}}}};
    case Effect::Kind::seekTo:
        return QJsonObject{{"seekTo", QJsonObject{{"slot", slot(effect.slot)}, {"to", effect.time}}}};
    case Effect::Kind::seekBy:
        return QJsonObject{{"seekBy", QJsonObject{{"slot", slot(effect.slot)}, {"by", effect.time}}}};
    case Effect::Kind::play:
        return QJsonObject{{"play", slot(effect.slot)}};
    case Effect::Kind::pause:
        return QJsonObject{{"pause", slot(effect.slot)}};
    case Effect::Kind::show:
        return QJsonObject{{"show", base(effect.base)}};
    case Effect::Kind::setCover:
        return QJsonObject{{"setCover", cover(effect.cover)}};
    case Effect::Kind::setMuted:
        return QJsonObject{{"setMuted", effect.muted}};
    case Effect::Kind::notice:
        return QJsonObject{{"notice", notice(effect.notice)}};
    case Effect::Kind::quit:
        break;
    }
    return "quit";
}

static QJsonArray effects(const Effects &list)
{
    QJsonArray result;
    for (const Effect &entry : list)
        result.append(effect(entry));
    return result;
}

static QJsonValue command(const Command &command)
{
    switch (command.kind) {
    case Command::Kind::go:
        return "go";
    case Command::Kind::playPause:
        return "playPause";
    case Command::Kind::toggleCover:
        return QJsonObject{{"toggleCover", cover(command.cover)}};
    case Command::Kind::seekLive:
        return QJsonObject{{"seekLive", command.seconds}};
    case Command::Kind::restartLive:
        return "restartLive";
    case Command::Kind::parkArmed:
        return QJsonObject{{"parkArmed", command.seconds}};
    case Command::Kind::parkArmedAt:
        return QJsonObject{{"parkArmedAt", command.seconds}};
    case Command::Kind::armNext:
        return "armNext";
    case Command::Kind::armPrevious:
        return "armPrevious";
    case Command::Kind::armNumber:
        return QJsonObject{{"armNumber", command.number}};
    case Command::Kind::arm:
        return QJsonObject{{"arm", command.number}};
    case Command::Kind::toggleMute:
        return "toggleMute";
    case Command::Kind::requestMode:
        return QJsonObject{{"requestMode", modeName(command.mode)}};
    case Command::Kind::unlockEditing:
        return "unlockEditing";
    case Command::Kind::lockEditing:
        return "lockEditing";
    case Command::Kind::requestQuit:
        return "requestQuit";
    case Command::Kind::confirmQuitByClick:
        return "confirmQuitByClick";
    case Command::Kind::armedReady:
        return QJsonObject{
            {"armedReady",
             QJsonObject{{"slot", slot(command.slot)}, {"file", path(command.file)}, {"duration", command.seconds}}}};
    case Command::Kind::liveEnded:
        break;
    }
    return QJsonObject{{"liveEnded", slot(command.slot)}};
}

static QJsonValue keyAction(const std::optional<KeyAction> &action)
{
    if (!action)
        return QJsonValue();
    return action->kind == KeyAction::Kind::toggleAdvanced ? QJsonValue("advanced") : command(action->command);
}

static QJsonValue snapshot(const ShowState &state)
{
    return QJsonObject{
        {"liveIndex", orNull(state.liveIndex())},
        {"armedIndex", orNull(state.armedIndex())},
        {"armedAt", state.armedAt()},
        {"armedReady", state.armedReady()},
        {"base", base(state.base())},
        {"cover", cover(state.cover())},
        {"livePlaying", state.livePlaying()},
        {"mode", modeName(state.mode())},
        {"muted", state.muted()},
        {"editUnlocked", state.editUnlocked()},
        {"pending", state.pending() ? notice(*state.pending()) : QJsonValue()},
    };
}

static QJsonValue logo(const Logo &logo)
{
    return QJsonObject{{"name", logo.name}, {"file", logo.path}, {"loops", logo.loops}};
}

static QJsonValue slotOverride(const SlotOverride &slot)
{
    switch (slot.kind) {
    case SlotOverride::Kind::useDefault:
        return "default";
    case SlotOverride::Kind::empty:
        return "empty";
    case SlotOverride::Kind::own:
        break;
    }
    return logo(slot.entry.logo());
}

// The number and title the app shows, from the file name when the show leaves them out.
static QJsonValue item(const Item &item)
{
    switch (item.kind) {
    case Item::Kind::clip: {
        const Clip &clip = item.clip;
        return QJsonObject{{"clip", QJsonObject{{"file", clip.file},
                                                {"number", orNull(clip.resolvedNumber())},
                                                {"title", clip.resolvedTitle()},
                                                {"plannedEnd", orNull(clip.plannedEndS)},
                                                {"tail", orNull(clip.tailS)},
                                                {"colour", orNull(clip.colour)},
                                                {"brief", orNull(clip.brief)}}}};
    }
    case Item::Kind::black:
        return "black";
    case Item::Kind::breakScreen:
        return QJsonObject{{"break", breakItem(item.breakItem)}};
    case Item::Kind::logo:
        return QJsonObject{{"logo", item.logo}};
    case Item::Kind::movie:
        break;
    }
    return QJsonObject{{"movie", item.movie}};
}

static QJsonArray items(const std::vector<Item> &list)
{
    QJsonArray result;
    for (const Item &entry : list)
        result.append(item(entry));
    return result;
}

static QJsonValue movie(const Movie &movie)
{
    return QJsonObject{{"title", movie.title}, {"colour", orNull(movie.colour)}, {"items", items(movie.items)}};
}

static QJsonValue concert(const Concert &concert)
{
    QJsonArray logos;
    for (const auto &entry : concert.logos)
        logos.append(entry ? logo(*entry) : QJsonValue());
    QJsonArray overrides;
    for (const SlotOverride &entry : concert.slotOverrides)
        overrides.append(slotOverride(entry));
    return QJsonObject{
        {"title", concert.title}, {"logos", logos}, {"slots", overrides}, {"items", items(concert.items)}};
}

} // namespace out

// --- Runners, one per vector file ---

// Steps may also call the ShowState methods replaceCues, applyEdit, cancelPending and read activePending.
static QJsonValue showState(const QJsonObject &input)
{
    ShowState state(in::cues(input.contains("cues") ? input["cues"] : QJsonArray()));
    if (input.contains("mode"))
        state.restoreMode(in::mode(input["mode"]));
    QJsonArray steps;
    for (const QJsonValue &entry : in::array(input["steps"], "steps")) {
        const QJsonObject step = in::object(entry, "step");
        const double now = in::number(step["at"], "at");
        std::optional<double> position;
        if (const auto value = in::present(step["livePosition"]))
            position = in::number(*value, "livePosition");
        const auto [tag, payload] = in::tagged(step["command"], "command");
        Effects effects;
        if (tag == QLatin1String("replaceCues")) {
            effects = state.replaceCues(in::cues(payload));
        } else if (tag == QLatin1String("applyEdit")) {
            const QJsonObject edit = in::object(payload, "applyEdit");
            std::vector<std::optional<int>> indexMap;
            for (const QJsonValue &index : in::array(edit["indexMap"], "indexMap"))
                indexMap.push_back(in::present(index) ? std::optional(int(in::integer(index, "indexMap")))
                                                      : std::nullopt);
            effects = state.applyEdit(in::cues(edit["cues"]), indexMap);
        } else if (tag == QLatin1String("cancelPending")) {
            state.cancelPending();
        } else if (tag == QLatin1String("activePending")) {
            const auto banner = state.activePending(now);
            steps.append(QJsonArray{QJsonObject{{"activePending", banner ? out::notice(*banner) : QJsonValue()}}});
            continue;
        } else {
            effects = state.handle(in::command(step["command"]), now, position);
        }
        steps.append(out::effects(effects));
    }
    return QJsonObject{{"steps", steps}, {"final", out::snapshot(state)}};
}

static QJsonValue fadesCover(const QJsonObject &input)
{
    QJsonArray result;
    for (const QJsonValue &entry : in::array(input["fadesCover"], "fadesCover")) {
        const QJsonObject row = in::object(entry, "fadesCover row");
        result.append(
            ShowState::fadesCover(in::cover(row["from"]), in::cover(row["to"]), in::boolean(row["withGo"], "withGo")));
    }
    return result;
}

// Through KeyMap::load as the app reads keymap.json; a null keymap means no file.
static QJsonValue keyMap(const QJsonObject &input)
{
    QTemporaryDir dir;
    const QString path = dir.filePath("keymap.json");
    if (const auto keymap = in::present(input["keymap"])) {
        QFile file(path);
        const QJsonDocument document =
            keymap->isArray() ? QJsonDocument(keymap->toArray()) : QJsonDocument(in::object(*keymap, "keymap"));
        if (!file.open(QIODevice::WriteOnly) || file.write(document.toJson(QJsonDocument::Compact)) < 0)
            throw InputError{"cannot write " + path};
    }
    const auto [map, error] = KeyMap::load(path);
    if (error)
        return QJsonObject{{"error", error->description()}};
    QJsonObject keys;
    for (const KeyAction &action : map.actions()) {
        for (const KeyChord &chord : map.chords(action))
            keys[chord.name()] = out::keyAction(action);
    }
    QJsonObject result{{"keys", keys}};
    if (!input.contains("presses"))
        return result;
    QJsonObject pressed;
    for (const QJsonValue &entry : in::array(input["presses"], "presses")) {
        const QString text = in::string(entry, "press");
        const auto chord = KeyChord::parse(text);
        if (!chord)
            throw InputError{"\"" + text + "\": no chord"};
        pressed[text] = out::keyAction(map.action(*chord));
    }
    result["presses"] = pressed;
    return result;
}

// The saved text is ShowLoader's writer output as lines; the file is each line plus "\n".
static QJsonValue models(const QJsonObject &input)
{
    const QString kind = in::string(input["kind"], "kind");
    const QByteArray data = QJsonDocument(in::object(input["show"], "show")).toJson(QJsonDocument::Compact);
    const QString file = root + "/show." + kind + ".json";
    try {
        if (kind == QLatin1String("movie")) {
            const Movie movie = ShowLoader::decode<Movie>(data, file);
            return QJsonObject{{"decoded", out::movie(movie)},
                               {"saved", QJsonArray::fromStringList(ShowLoader::text(movie).split('\n'))}};
        }
        if (kind == QLatin1String("concert")) {
            const Concert concert = ShowLoader::decode<Concert>(data, file);
            return QJsonObject{{"decoded", out::concert(concert)},
                               {"saved", QJsonArray::fromStringList(ShowLoader::text(concert).split('\n'))}};
        }
    } catch (const ShowError &error) {
        return QJsonObject{{"error", error.description()}};
    } catch (const WriteError &error) {
        throw InputError{error.message};
    }
    throw InputError{"kind \"" + kind + "\": not movie or concert"};
}

static QJsonValue run(const QString &module, const QJsonValue &value)
{
    const QJsonObject input = in::object(value, "input");
    if (module == QLatin1String("showstate"))
        return input.contains("fadesCover") ? fadesCover(input) : showState(input);
    if (module == QLatin1String("keymap"))
        return keyMap(input);
    if (module == QLatin1String("models"))
        return models(input);
    throw InputError{"no runner for " + module};
}

// --- Comparison, as VectorJSON.difference: numbers as doubles, strings byte for byte ---

static QString flat(const QJsonValue &value)
{
    const QString text = QString::fromUtf8(QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact));
    return text.mid(1, text.size() - 2);
}

static int rank(const QString &key)
{
    static const QStringList leading = {"format", "name", "input", "expected", "type"};
    const qsizetype index = leading.indexOf(key);
    return int(index < 0 ? leading.size() : index);
}

struct Difference
{
    QString path;
    QString stored;
    QString computed;
};

static std::optional<Difference> difference(const QJsonValue &stored, const QJsonValue &computed, const QString &path)
{
    if (stored.isArray() && computed.isArray()) {
        const QJsonArray old = stored.toArray();
        const QJsonArray now = computed.toArray();
        const qsizetype common = std::min(old.size(), now.size());
        for (qsizetype index = 0; index < common; ++index) {
            if (auto found = difference(old[index], now[index], path + '[' + QString::number(index) + ']'))
                return found;
        }
        if (old.size() == now.size())
            return std::nullopt;
        return Difference{path + '[' + QString::number(common) + ']',
                          common < old.size() ? flat(old[common]) : "missing",
                          common < now.size() ? flat(now[common]) : "missing"};
    }
    if (stored.isObject() && computed.isObject()) {
        const QJsonObject old = stored.toObject();
        const QJsonObject now = computed.toObject();
        QStringList keys = old.keys();
        for (const QString &key : now.keys()) {
            if (!old.contains(key))
                keys.append(key);
        }
        std::sort(keys.begin(), keys.end(), [](const QString &a, const QString &b) {
            return std::make_pair(rank(a), a) < std::make_pair(rank(b), b);
        });
        for (const QString &key : keys) {
            if (!old.contains(key) || !now.contains(key)) {
                return Difference{path + '.' + key, old.contains(key) ? flat(old[key]) : "missing",
                                  now.contains(key) ? flat(now[key]) : "missing"};
            }
            if (auto found = difference(old[key], now[key], path + '.' + key))
                return found;
        }
        return std::nullopt;
    }
    if (stored.isDouble() && computed.isDouble())
        return stored.toDouble() == computed.toDouble() ? std::nullopt
                                                        : std::optional(Difference{path, flat(stored), flat(computed)});
    if (flat(stored) == flat(computed))
        return std::nullopt;
    return Difference{path, flat(stored), flat(computed)};
}

static const QStringList modules = {"showstate", "keymap", "models"};

void TestVectors::replays_data()
{
    QTest::addColumn<QString>("module");
    QTest::addColumn<QJsonObject>("entry");
    const QString folder = qEnvironmentVariable("SUBITO_VECTORS", QStringLiteral(SUBITO_VECTORS));
    for (const QString &module : modules) {
        QFile file(folder + '/' + module + ".json");
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName() + ": " + file.errorString()));
        QJsonParseError error;
        const QJsonObject vectors = QJsonDocument::fromJson(file.readAll(), &error).object();
        QVERIFY2(error.error == QJsonParseError::NoError, qPrintable(module + ".json: " + error.errorString()));
        QVERIFY2(vectors["format"] == QJsonValue(1), qPrintable(module + ".json: format is not 1"));
        const QJsonArray cases = vectors["cases"].toArray();
        QVERIFY2(!cases.isEmpty(), qPrintable(module + ".json: no cases"));
        for (qsizetype index = 0; index < cases.size(); ++index) {
            const QJsonObject entry = cases[index].toObject();
            const QString name = entry["name"].isString() ? entry["name"].toString() : "#" + QString::number(index);
            QTest::newRow(qPrintable(module + ".json: " + name)) << module << entry;
        }
        qInfo("%s.json: %lld cases", qPrintable(module), static_cast<long long>(cases.size()));
    }
}

void TestVectors::replays()
{
    QFETCH(QString, module);
    QFETCH(QJsonObject, entry);
    const QString label = module + ".json, case \"" + entry["name"].toString() + '"';
    QJsonValue computed;
    try {
        computed = run(module, entry["input"]);
    } catch (const InputError &error) {
        QFAIL(qPrintable(label + ": " + error.description));
    }
    QVERIFY2(entry.contains("expected"), qPrintable(label + ": no expected value, run make vectors"));
    if (const auto found = difference(entry["expected"], computed, "expected")) {
        QFAIL(qPrintable(label + ": " + found->path + " is " + found->stored + " in the file, the C++ core gives " +
                         found->computed));
    }
}

QTEST_GUILESS_MAIN(TestVectors)
#include "tst_vectors.moc"
