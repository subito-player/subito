#include "cheatsheet.h"
#include "checkcommand.h"
#include "checkreport.h"
#include "clock.h"
#include "conversion.h"
#include "displayroles.h"
#include "dropkind.h"
#include "keymap.h"
#include "launcharguments.h"
#include "mcpserver.h"
#include "outputpresentation.h"
#include "paths.h"
#include "preflight.h"
#include "recovery.h"
#include "screengeometry.h"
#include "showdocument.h"
#include "showloader.h"
#include "showstate.h"
#include "slots.h"
#include "stress.h"
#include "texttail.h"
#include "update.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <set>
#include <variant>

// Replays Tests/vectors against the C++ core, as Tests/CueCoreTests/VectorTests.swift does against CueCore.
class TestVectors : public QObject
{
    Q_OBJECT

private slots:
    void replays_data();
    void replays();
    void mcpThroughTheApp_data();
    void mcpThroughTheApp();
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

// --- Files under a case's $ROOT (VectorDisk): "$ROOT/..." maps to a fresh folder, anything else stays as written ---

static QString flat(const QJsonValue &value);

struct Disk
{
    QString root;

    QString path(const QJsonValue &value, const QString &what) const
    {
        const QString text = in::string(value, what);
        return text.startsWith(QLatin1String("$ROOT/")) ? root + text.mid(5) : text;
    }

    // "$ROOT/a.movie.json#2".
    Place place(const QJsonValue &value) const
    {
        const QString text = in::string(value, "place");
        const qsizetype hash = text.lastIndexOf('#');
        bool ok = false;
        const int index = hash < 0 ? 0 : text.mid(hash + 1).toInt(&ok);
        if (!ok)
            throw InputError{"place \"" + text + "\": no #index"};
        return Place{path(text.left(hash), "place"), index};
    }

    // "default", "empty" or { "name", "file" }.
    SlotOverride slotOverride(const QJsonValue &value) const
    {
        if (value == QJsonValue("default"))
            return {};
        if (value == QJsonValue("empty"))
            return {SlotOverride::Kind::empty};
        const QJsonObject fields = in::object(value, "slot");
        return SlotOverride::own({in::string(fields["name"], "name"), path(fields["file"], "file")});
    }

    QString out(const QString &path) const
    {
        const QString normal = path.normalized(QString::NormalizationForm_C);
        const QString base = root.normalized(QString::NormalizationForm_C);
        return normal.startsWith(base + '/') ? "$ROOT" + normal.mid(base.size()) : normal;
    }

    QString out(const Place &place) const { return out(place.file) + '#' + QString::number(place.index); }

    QJsonValue outOverride(const SlotOverride &slot) const
    {
        switch (slot.kind) {
        case SlotOverride::Kind::useDefault:
            return "default";
        case SlotOverride::Kind::empty:
            return "empty";
        case SlotOverride::Kind::own:
            break;
        }
        return QJsonObject{{"name", slot.entry.name}, {"file", out(slot.entry.file)}};
    }

    QJsonValue cue(const Cue &cue) const
    {
        QJsonObject fields;
        switch (cue.kind) {
        case Cue::Kind::clip:
            fields = {{"type", "clip"},
                      {"file", out(cue.url)},
                      {"title", cue.clip.resolvedTitle().normalized(QString::NormalizationForm_C)}};
            break;
        case Cue::Kind::black:
            fields = {{"type", "black"}};
            break;
        case Cue::Kind::breakScreen:
            fields = out::breakItem(cue.item);
            fields["type"] = "break";
            break;
        case Cue::Kind::logo:
            fields = {{"type", "logo"}, {"logo", cue.logo}};
            break;
        }
        if (cue.movieIndex)
            fields["movie"] = *cue.movieIndex;
        return fields;
    }

    // A ShowError as the app shows it; a missing file by its path, which differs per platform.
    QJsonValue error(const ShowError &error) const
    {
        if (error.kind == ShowError::Kind::fileMissing)
            return QJsonObject{{"missing", out(error.file)}};
        return error.description();
    }

    // Relative path to content: an object or array is written as JSON, a string as text, a path ending in / a folder.
    void create(const QJsonValue &value) const
    {
        if (!in::present(value))
            return;
        const QJsonObject files = in::object(value, "files");
        for (auto entry = files.begin(); entry != files.end(); ++entry) {
            const QString file = root + '/' + entry.key();
            if (entry.key().endsWith('/')) {
                if (!QDir().mkpath(file))
                    throw InputError{"cannot create " + file};
            } else {
                write(entry.value(), file);
            }
        }
    }

    void write(const QJsonValue &content, const QString &file) const
    {
        const QByteArray data = content.isString() ? content.toString().toUtf8() : flat(content).toUtf8();
        QFile handle(file);
        if (!QDir().mkpath(paths::folder(file)) || !handle.open(QIODevice::WriteOnly) ||
            handle.write(data) != data.size())
            throw InputError{"cannot write " + file};
    }

    QJsonArray lines(const QString &file) const
    {
        QFile handle(file);
        if (!handle.open(QIODevice::ReadOnly))
            throw InputError{"cannot read " + file};
        return QJsonArray::fromStringList(QString::fromUtf8(handle.readAll()).split('\n'));
    }

    // Every file and folder under $ROOT, folders with a trailing /, NFC, in code point order.
    QJsonArray tree() const
    {
        QStringList entries;
        QDirIterator walker(root, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                            QDirIterator::Subdirectories);
        while (walker.hasNext()) {
            const QString file = walker.next();
            entries.append(file.mid(root.size() + 1).normalized(QString::NormalizationForm_C) +
                           (walker.fileInfo().isDir() ? "/" : ""));
        }
        std::sort(entries.begin(), entries.end(),
                  [](const QString &a, const QString &b) { return a.toUcs4() < b.toUcs4(); });
        return QJsonArray::fromStringList(entries);
    }
};

// A fresh folder as $ROOT, symlinks resolved, so paths the core resolves map back to it.
template <typename F> static QJsonValue onDisk(F body)
{
    QTemporaryDir dir;
    if (!dir.isValid())
        throw InputError{"no temporary folder: " + dir.errorString()};
    return body(Disk{QFileInfo(dir.path()).canonicalFilePath()});
}

static bool flag(const QJsonObject &fields, const QString &key)
{
    const auto value = in::present(fields[key]);
    return value && in::boolean(*value, key);
}

static QJsonValue nfc(const QJsonValue &value)
{
    if (value.isString())
        return value.toString().normalized(QString::NormalizationForm_C);
    if (value.isArray()) {
        QJsonArray result;
        for (const QJsonValue &entry : value.toArray())
            result.append(nfc(entry));
        return result;
    }
    if (value.isObject()) {
        QJsonObject result = value.toObject();
        for (auto entry = result.begin(); entry != result.end(); ++entry)
            entry.value() = nfc(entry.value());
        return result;
    }
    return value;
}

template <typename T> static T decodeJSON(const QJsonValue &value, const QString &what)
{
    try {
        return T::decode(json::Decoder(QJsonValue(in::object(value, what)), {}));
    } catch (const json::DecodingError &error) {
        throw InputError{what + ": " + error.description()};
    }
}

// --- document ---

static Edit edit(const QJsonValue &value, const Disk &disk)
{
    const auto [tag, payload] = in::tagged(value, "edit");
    Edit edit;
    if (tag == QLatin1String("delete")) {
        edit.kind = Edit::Kind::remove;
        edit.place = disk.place(payload);
        return edit;
    }
    if (tag == QLatin1String("renameConcert")) {
        edit.kind = Edit::Kind::renameConcert;
        edit.text = in::string(payload, tag);
        return edit;
    }
    const QJsonObject fields = in::object(payload, tag);
    if (fields.contains("at") && tag != QLatin1String("insertMovie"))
        edit.place = disk.place(fields["at"]);
    const auto text = [&](const char *key) { return in::string(fields[key], key); };
    if (tag == QLatin1String("insert")) {
        edit.kind = Edit::Kind::insert;
        edit.item = decodeJSON<Item>(fields["item"], "item");
    } else if (tag == QLatin1String("insertClips")) {
        edit.kind = Edit::Kind::insertClips;
        for (const QJsonValue &file : in::array(fields["files"], "files"))
            edit.files.append(disk.path(file, "file"));
    } else if (tag == QLatin1String("insertMovie")) {
        edit.kind = Edit::Kind::insertMovie;
        edit.movie = decodeJSON<Movie>(fields["movie"], "movie");
        edit.file = disk.path(fields["file"], "file");
        edit.number = int(in::integer(fields["at"], "at"));
    } else if (tag == QLatin1String("move")) {
        edit.kind = Edit::Kind::move;
        edit.place = disk.place(fields["from"]);
        edit.number = int(in::integer(fields["to"], "to"));
    } else if (tag == QLatin1String("renameMovie")) {
        edit.kind = Edit::Kind::renameMovie;
        edit.file = disk.path(fields["file"], "file");
        edit.text = text("title");
    } else if (tag == QLatin1String("renameClip")) {
        edit.kind = Edit::Kind::renameClip;
        edit.text = text("title");
    } else if (tag == QLatin1String("setBrief")) {
        edit.kind = Edit::Kind::setBrief;
        edit.text = text("text");
    } else if (tag == QLatin1String("setBreakText")) {
        edit.kind = Edit::Kind::setBreakText;
        edit.text = text("text");
    } else if (tag == QLatin1String("setClipTimes")) {
        edit.kind = Edit::Kind::setClipTimes;
        if (const auto value = in::present(fields["plannedEnd"]))
            edit.plannedEndS = in::number(*value, "plannedEnd");
        if (const auto value = in::present(fields["tail"]))
            edit.tailS = in::number(*value, "tail");
    } else if (tag == QLatin1String("setBreak")) {
        edit.kind = Edit::Kind::setBreak;
        edit.minutes = in::number(fields["minutes"], "minutes");
        edit.countdown = in::boolean(fields["countdown"], "countdown");
    } else if (tag == QLatin1String("setLogo")) {
        edit.kind = Edit::Kind::setLogo;
        edit.number = int(in::integer(fields["logo"], "logo"));
    } else if (tag == QLatin1String("replaceClipFile")) {
        edit.kind = Edit::Kind::replaceClipFile;
        edit.file = disk.path(fields["file"], "file");
    } else if (tag == QLatin1String("setPicture")) {
        edit.kind = Edit::Kind::setPicture;
        edit.number = int(in::integer(fields["picture"], "picture"));
        edit.change = disk.slotOverride(fields["to"]);
    } else {
        throw InputError{"edit \"" + tag + "\" unknown"};
    }
    return edit;
}

static QString refusalName(EditRefusal refusal)
{
    switch (refusal) {
    case EditRefusal::liveItemLocked:
        return QStringLiteral("liveItemLocked");
    case EditRefusal::movieInMovie:
        return QStringLiteral("movieInMovie");
    case EditRefusal::clipInConcert:
        return QStringLiteral("clipInConcert");
    case EditRefusal::noSuchItem:
        break;
    }
    return QStringLiteral("noSuchItem");
}

static QJsonValue snapshot(const ShowDocument &document, const Disk &disk)
{
    QJsonArray logos;
    for (const auto &logo : document.logos()) {
        if (logo)
            logos.append(QJsonObject{{logo->kind == LogoFile::Kind::loop ? "loop" : "image", disk.out(logo->url)}});
        else
            logos.append(QJsonValue());
    }
    QJsonArray cues;
    for (const Cue &cue : document.cues())
        cues.append(disk.cue(cue));
    QJsonArray rows;
    for (const Row &row : document.rows()) {
        QJsonObject fields;
        if (row.kind == Row::Kind::movie)
            fields = {{"header", row.number}, {"title", row.title.normalized(QString::NormalizationForm_C)}};
        else
            fields = {{"cue", row.number}};
        if (row.place)
            fields["place"] = disk.out(*row.place);
        if (row.movie)
            fields["movie"] = disk.out(*row.movie);
        rows.append(fields);
    }
    return QJsonObject{{"url", disk.out(document.url())},
                       {"title", document.title().normalized(QString::NormalizationForm_C)},
                       {"logos", logos},
                       {"cues", cues},
                       {"rows", rows}};
}

static ShowDocument open(const QString &path, bool readOnly)
{
    return readOnly ? ShowDocument::loadReadOnly(path) : ShowDocument::load(path);
}

static QJsonValue document(const QJsonObject &input, const Disk &disk)
{
    disk.create(input["files"]);
    const QString path = disk.path(input["open"], "open");
    const bool readOnly = flag(input, "readOnly");
    const bool autosave = flag(input, "autosave");
    std::optional<ShowDocument> document;
    try {
        document = open(path, readOnly);
    } catch (const ShowError &error) {
        return QJsonObject{{"error", disk.error(error)}, {"tree", disk.tree()}};
    }
    QJsonArray steps;
    for (const QJsonValue &entry : in::array(input.contains("steps") ? input["steps"] : QJsonArray(), "steps")) {
        const QJsonObject step = in::object(entry, "step");
        std::optional<int> live;
        if (const auto value = in::present(step["live"]))
            live = int(in::integer(*value, "live"));
        if (step.contains("edit")) {
            const EditOutcome outcome = document->apply(edit(step["edit"], disk), live);
            if (const auto *refusal = std::get_if<EditRefusal>(&outcome)) {
                steps.append(QJsonObject{{"refused", refusalName(*refusal)}});
                continue;
            }
            const EditResult &result = std::get<EditResult>(outcome);
            document = result.document;
            QJsonArray indexMap;
            for (const auto &index : result.indexMap)
                indexMap.append(out::orNull(index));
            QJsonArray changed;
            for (const QString &file : result.changed)
                changed.append(disk.out(file));
            QJsonObject fields{{"indexMap", indexMap},
                               {"changed", changed},
                               {"touched", result.touched ? QJsonValue(disk.out(*result.touched)) : QJsonValue()}};
            if (autosave) {
                QJsonObject saved;
                for (const QString &file : result.changed) {
                    try {
                        document->save(file);
                    } catch (const WriteError &error) {
                        throw InputError{error.message};
                    }
                    saved[disk.out(file)] = disk.lines(file);
                }
                fields["saved"] = saved;
            }
            steps.append(fields);
        } else if (step.contains("isLocked")) {
            steps.append(document->isLocked(disk.place(step["isLocked"]), live));
        } else if (step.contains("insertionPlace")) {
            static const QHash<QString, Addition> additions = {
                {"clip", Addition::clip}, {"item", Addition::item}, {"movie", Addition::movie}};
            const QString name = in::string(step["insertionPlace"], "insertionPlace");
            if (!additions.contains(name))
                throw InputError{"insertionPlace: not clip, item or movie"};
            std::optional<Place> selected;
            if (const auto value = in::present(step["selected"]))
                selected = disk.place(*value);
            const auto place = document->insertionPlace(additions.value(name), selected);
            steps.append(place ? QJsonValue(disk.out(*place)) : QJsonValue());
        } else if (step.contains("dropPlace")) {
            const qint64 index = in::integer(step["onto"], "onto");
            if (index < 0 || size_t(index) >= document->rows().size())
                throw InputError{"onto: no row"};
            const auto target = document->dropPlace(disk.place(step["dropPlace"]), document->rows()[index]);
            steps.append(target ? QJsonValue(disk.out(*target)) : QJsonValue());
        } else if (step.contains("save")) {
            try {
                document->save(disk.path(step["save"], "save"));
                steps.append("saved");
            } catch (const ShowError &error) {
                steps.append(QJsonObject{{"error", disk.error(error)}});
            }
        } else if (step.contains("sameAs")) {
            steps.append(open(disk.path(step["sameAs"], "sameAs"), flag(step, "readOnly")) == *document);
        } else {
            throw InputError{"step: no edit, isLocked, insertionPlace, dropPlace, save or sameAs"};
        }
    }
    return QJsonObject{{"steps", steps}, {"final", snapshot(*document, disk)}, {"tree", disk.tree()}};
}

// --- loader ---

static QJsonValue loader(const QJsonObject &input, const Disk &disk)
{
    disk.create(input["files"]);
    QJsonArray steps;
    for (const QJsonValue &entry : in::array(input["steps"], "steps")) {
        const auto [tag, payload] = in::tagged(entry, "step");
        if (tag == QLatin1String("write")) {
            disk.create(payload);
            steps.append("written");
            continue;
        }
        if (tag == QLatin1String("relativePath")) {
            const QJsonObject fields = in::object(payload, tag);
            steps.append(
                disk.out(ShowLoader::relativePath(disk.path(fields["to"], "to"), disk.path(fields["from"], "from"))));
            continue;
        }
        const QString path = disk.path(payload, tag);
        try {
            if (tag == QLatin1String("movieFromFolder")) {
                steps.append(QJsonObject{{"movie", nfc(out::movie(ShowLoader::movieFromFolder(path)))}});
            } else if (tag == QLatin1String("movieFile")) {
                steps.append(QJsonObject{{"url", disk.out(ShowLoader::movieFile(path))}});
            } else if (tag == QLatin1String("importFolder")) {
                steps.append(QJsonObject{{"url", disk.out(ShowLoader::importFolder(path))}});
            } else if (tag == QLatin1String("openMovie")) {
                const auto [file, movie] = ShowLoader::openMovie(path);
                steps.append(QJsonObject{{"url", disk.out(file)}, {"movie", nfc(out::movie(movie))}});
            } else if (tag == QLatin1String("createConcert")) {
                steps.append(QJsonObject{{"url", disk.out(ShowLoader::createConcert(path))}});
            } else if (tag == QLatin1String("loadMovie")) {
                steps.append(QJsonObject{{"movie", nfc(out::movie(ShowLoader::loadMovie(path)))}});
            } else if (tag == QLatin1String("loadConcert")) {
                QJsonArray cues;
                for (const Cue &cue : ShowLoader::flatten(ShowLoader::loadConcert(path)))
                    cues.append(disk.cue(cue));
                steps.append(QJsonObject{{"cues", cues}});
            } else if (tag == QLatin1String("read")) {
                steps.append(disk.lines(path));
            } else {
                throw InputError{"step \"" + tag + "\" unknown"};
            }
        } catch (const ShowError &error) {
            steps.append(QJsonObject{{"error", disk.error(error)}});
        } catch (const WriteError &error) {
            throw InputError{error.message};
        }
    }
    return QJsonObject{{"steps", steps}, {"tree", disk.tree()}};
}

// --- slots ---

struct PictureInputs
{
    SlotSet defaults;
    std::optional<Concert> concert;
    std::optional<QString> file;
};

static PictureInputs pictureInputs(const QJsonValue &value)
{
    const QJsonObject fields = in::object(value, "pictures");
    PictureInputs inputs;
    if (const auto defaults = in::present(fields["defaults"]))
        inputs.defaults = decodeJSON<SlotSet>(*defaults, "defaults");
    if (const auto concert = in::present(fields["concert"]))
        inputs.concert = decodeJSON<Concert>(*concert, "concert");
    if (const auto file = in::present(fields["concertFile"]))
        inputs.file = in::url(*file);
    return inputs;
}

static PictureChange change(const QJsonValue &value)
{
    const auto [tag, payload] = in::tagged(value, "change");
    if (tag == QLatin1String("empty"))
        return {};
    if (tag == QLatin1String("name"))
        return {PictureChange::Kind::name, in::string(payload, "name")};
    if (tag == QLatin1String("file"))
        return {PictureChange::Kind::file, in::string(payload, "file")};
    throw InputError{"change \"" + tag + "\" unknown"};
}

static PictureScope scope(const QJsonValue &value)
{
    if (value == QJsonValue("thisConcert"))
        return PictureScope::thisConcert;
    if (value == QJsonValue("everyConcert"))
        return PictureScope::everyConcert;
    throw InputError{"scope: not thisConcert or everyConcert"};
}

static QJsonValue picture(const std::optional<Picture> &picture)
{
    if (!picture)
        return QJsonValue();
    return QJsonObject{{"name", picture->name},
                       {picture->file.kind == LogoFile::Kind::loop ? "loop" : "image", out::path(picture->file.url)},
                       {"source", picture->source == PictureSource::concert ? "concert" : "defaultSet"}};
}

static QString masked(QString path)
{
    static const QRegularExpression time(QStringLiteral("broken-[0-9]{8}-[0-9]{6}"));
    return path.replace(time, QStringLiteral("broken-<time>"));
}

static QJsonValue slotSet(const SlotSet &set)
{
    QJsonArray logos;
    for (const auto &logo : set.logos)
        logos.append(logo ? out::logo(*logo) : QJsonValue());
    QJsonArray entries;
    for (const auto &entry : set.slotEntries)
        entries.append(entry ? QJsonValue(QJsonObject{{"name", entry->name}, {"file", entry->file}}) : QJsonValue());
    return QJsonObject{{"format", set.format}, {"logos", logos}, {"slots", entries}};
}

// The default set's file: load, change, save over a broken file; set-aside names have their time masked.
static QJsonValue slotsFile(const QJsonObject &input, const Disk &disk)
{
    const QString file = disk.root + '/' + SlotSet::fileName;
    if (const auto content = in::present(input["content"]))
        disk.write(*content, file);
    SlotSet set;
    QJsonArray steps;
    for (const QJsonValue &entry : in::array(input["steps"], "steps")) {
        const auto [tag, payload] = in::tagged(entry, "step");
        if (tag == QLatin1String("load")) {
            const auto [loaded, error] = SlotSet::load(file);
            set = loaded;
            steps.append(QJsonObject{{"set", slotSet(set)}, {"error", error ? disk.error(*error) : QJsonValue()}});
        } else if (tag == QLatin1String("setPicture")) {
            const QJsonObject fields = in::object(payload, tag);
            set.setPicture(int(in::integer(fields["picture"], "picture")), disk.slotOverride(fields["to"]));
            steps.append(slotSet(set));
        } else if (tag == QLatin1String("save")) {
            const QJsonObject fields = in::object(payload, tag);
            const auto now = QDateTime::fromMSecsSinceEpoch(qint64(in::number(fields["now"], "now") * 1000));
            std::optional<QString> aside;
            try {
                aside = set.save(file, in::boolean(fields["overBroken"], "overBroken"), now);
            } catch (const WriteError &error) {
                throw InputError{error.message};
            }
            steps.append(QJsonObject{{"aside", aside ? QJsonValue(masked(disk.out(*aside))) : QJsonValue()},
                                     {"asideText", aside ? QJsonValue(disk.lines(*aside)) : QJsonValue()},
                                     {"saved", disk.lines(file)}});
        } else if (tag == QLatin1String("write")) {
            disk.write(payload, file);
            steps.append("written");
        } else {
            throw InputError{"step \"" + tag + "\" unknown"};
        }
    }
    QJsonArray tree;
    for (const QJsonValue &name : disk.tree())
        tree.append(masked(name.toString()));
    return QJsonObject{{"steps", steps}, {"tree", tree}};
}

// `slots` is a Qt keyword.
static QJsonValue pictureSlots(const QJsonObject &input)
{
    if (input.contains("refusesCover")) {
        QJsonArray result;
        for (const QJsonValue &entry : in::array(input["refusesCover"], "refusesCover")) {
            const QJsonObject row = in::object(entry, "refusesCover row");
            std::set<qint64> showable;
            for (const QJsonValue &number : in::array(row["showable"], "showable"))
                showable.insert(in::integer(number, "showable"));
            result.append(ShowState::refusesCover(in::command(row["command"]), in::cover(row["cover"]), showable));
        }
        return result;
    }
    if (input.contains("merge")) {
        const PictureInputs inputs = pictureInputs(input["merge"]);
        QJsonArray result;
        for (const auto &entry : Pictures::merge(inputs.defaults, inputs.concert, inputs.file))
            result.append(picture(entry));
        return result;
    }
    if (input.contains("write")) {
        const PictureInputs inputs = pictureInputs(input["write"]);
        const auto pictures = Pictures::merge(inputs.defaults, inputs.concert, inputs.file);
        const Disk disk{root};
        QJsonArray result;
        for (const QJsonValue &entry : in::array(in::object(input["write"], "write")["rows"], "rows")) {
            const QJsonObject row = in::object(entry, "write row");
            const qint64 number = in::integer(row["picture"], "picture");
            if (number < 1 || size_t(number) > pictures.size())
                throw InputError{"no picture"};
            const auto write = Pictures::write(change(row["change"]), int(number), pictures[number - 1], inputs.concert,
                                               scope(row["scope"]));
            const auto side = [&](const std::optional<SlotOverride> &slot) {
                return slot ? disk.outOverride(*slot) : QJsonValue();
            };
            result.append(write ? QJsonValue(QJsonObject{{"defaultSet", side(write->defaultSet)},
                                                         {"concert", side(write->concert)}})
                                : QJsonValue());
        }
        return result;
    }
    if (input.contains("inspector")) {
        const PictureInputs inputs = pictureInputs(input["inspector"]);
        const auto pictures = Pictures::merge(inputs.defaults, inputs.concert, inputs.file);
        QJsonArray result;
        for (int number = 1; number <= pictureCount; ++number) {
            const auto canEmpty = [&](PictureScope scope) {
                return Pictures::canEmpty(number, pictures[number - 1], inputs.defaults, inputs.concert, scope);
            };
            result.append(QJsonObject{{"concertOverrides", Pictures::concertOverrides(number, inputs.concert)},
                                      {"canEmpty", QJsonObject{{"thisConcert", canEmpty(PictureScope::thisConcert)},
                                                               {"everyConcert", canEmpty(PictureScope::everyConcert)}}},
                                      {"slotName", Pictures::slotName(pictures[number - 1], number)}});
        }
        return result;
    }
    if (input.contains("file"))
        return onDisk([&](const Disk &disk) { return slotsFile(in::object(input["file"], "file"), disk); });
    throw InputError{"slots: no refusesCover, merge, write, inspector or file"};
}

// --- recovery ---

static QJsonValue launchPlan(const LaunchPlan &plan)
{
    switch (plan.kind) {
    case LaunchPlan::Kind::open:
        return QJsonObject{{"open", plan.show}};
    case LaunchPlan::Kind::recover:
        return QJsonObject{{"recover", QJsonObject{{"show", plan.show},
                                                   {"mode", modeName(plan.mode)},
                                                   {"arm", out::orNull(plan.armIndex)},
                                                   {"at", plan.at}}}};
    case LaunchPlan::Kind::skipRecovery:
        return QJsonObject{{"skipRecovery", QJsonObject{{"show", plan.show}, {"mode", modeName(plan.mode)}}}};
    case LaunchPlan::Kind::empty:
        break;
    }
    return "empty";
}

static QJsonValue recoveryState(const RecoveryState &state)
{
    return QJsonObject{{"showPath", out::orNull(state.showPath)},
                       {"mode", modeName(state.mode)},
                       {"liveIndex", out::orNull(state.liveIndex)},
                       {"livePosition", out::orNull(state.livePosition)},
                       {"cover", out::cover(state.cover)},
                       {"cleanExit", state.cleanExit},
                       {"recoveries", state.recoveries},
                       {"savedAt", double(state.savedAt.toMSecsSinceEpoch()) / 1000}};
}

static QJsonValue recovery(const QJsonObject &input)
{
    if (input.contains("plan")) {
        QJsonArray result;
        for (const QJsonValue &entry : in::array(input["plan"], "plan")) {
            result.append(onDisk([&](const Disk &disk) -> QJsonValue {
                const QJsonObject row = in::object(entry, "plan row");
                const QString file = disk.root + "/state.json";
                if (const auto content = in::present(row["state"]))
                    disk.write(*content, file);
                const auto state = Recovery::load(file);
                std::optional<QString> argument;
                if (const auto value = in::present(row["argument"]))
                    argument = in::string(*value, "argument");
                const LaunchPlan plan = Recovery::plan(state, argument);
                return QJsonObject{{"plan", launchPlan(plan)}, {"recoveries", Recovery::recoveries(plan, state)}};
            }));
        }
        return result;
    }
    if (input.contains("save")) {
        return onDisk([&](const Disk &disk) -> QJsonValue {
            const QString file = disk.root + "/state.json";
            disk.write(input["save"], file);
            const auto loaded = Recovery::load(file);
            if (!loaded)
                return QJsonObject{{"loaded", QJsonValue()}};
            const QString target = disk.root + "/app/state.json";
            try {
                Recovery::save(*loaded, target);
            } catch (const WriteError &error) {
                throw InputError{error.message};
            }
            return QJsonObject{{"loaded", recoveryState(*loaded)},
                               {"saved", disk.lines(target)},
                               {"same", Recovery::load(target) == loaded}};
        });
    }
    throw InputError{"recovery: no plan or save"};
}

// --- clock, displayroles, misc ---

static QJsonValue clock(const QJsonObject &input)
{
    QJsonArray result;
    if (input.contains("seconds")) {
        for (const QJsonValue &text : in::array(input["seconds"], "seconds"))
            result.append(out::orNull(Clock::seconds(in::string(text, "seconds"))));
        return result;
    }
    if (input.contains("text")) {
        for (const QJsonValue &value : in::array(input["text"], "text"))
            result.append(Clock::text(in::number(value, "text")));
        return result;
    }
    throw InputError{"clock: no seconds or text"};
}

static QJsonValue displayRoles(const QJsonObject &input)
{
    const auto id = [](const QJsonValue &value, const QString &what) { return quint32(in::integer(value, what)); };
    QJsonArray result;
    for (const QJsonValue &entry : in::array(input["roles"], "roles")) {
        const QJsonObject row = in::object(entry, "roles row");
        std::vector<DisplayInfo> displays;
        for (const QJsonValue &display : in::array(row["displays"], "displays")) {
            const QJsonObject fields = in::object(display, "display");
            std::optional<quint32> mirrorOf;
            if (const auto value = in::present(fields["mirrorOf"]))
                mirrorOf = id(*value, "mirrorOf");
            const auto active = in::present(fields["active"]);
            displays.push_back(DisplayInfo::make(id(fields["id"], "id"), mirrorOf, flag(fields, "builtIn"),
                                                 !active || in::boolean(*active, "active")));
        }
        std::optional<quint32> preferred;
        if (const auto value = in::present(row["preferred"]))
            preferred = id(*value, "preferred");
        const DisplayRoles roles(displays, id(row["main"], "main"), preferred);
        QJsonArray candidates;
        for (const quint32 candidate : roles.candidates)
            candidates.append(qint64(candidate));
        const auto number = [](const std::optional<quint32> &value) {
            return value ? QJsonValue(qint64(*value)) : QJsonValue();
        };
        result.append(QJsonObject{{"control", qint64(roles.control)},
                                  {"candidates", candidates},
                                  {"output", number(roles.output)},
                                  {"mirror", number(roles.mirror)}});
    }
    return result;
}

static std::vector<double> numbers(const QJsonValue &value, std::optional<qsizetype> count)
{
    std::vector<double> list;
    for (const QJsonValue &entry : in::array(value, "numbers"))
        list.push_back(in::number(entry, "number"));
    if (count && qsizetype(list.size()) != *count)
        throw InputError{"numbers: wrong count"};
    return list;
}

static QJsonValue stats(const std::optional<TimingStats> &stats)
{
    if (!stats)
        return QJsonValue();
    return QJsonObject{
        {"count", qint64(stats->count)}, {"min", stats->min}, {"average", stats->average}, {"max", stats->max}};
}

static QJsonArray doubles(const std::vector<double> &values)
{
    QJsonArray result;
    for (const double value : values)
        result.append(value);
    return result;
}

static QJsonValue misc(const QJsonObject &input)
{
    QJsonArray result;
    const auto rows = [&](const QString &key) {
        std::vector<QJsonObject> list;
        for (const QJsonValue &entry : in::array(input[key], key))
            list.push_back(in::object(entry, key));
        return list;
    };
    if (input.contains("launchArguments")) {
        for (const QJsonValue &list : in::array(input["launchArguments"], "launchArguments")) {
            QStringList arguments;
            for (const QJsonValue &argument : in::array(list, "arguments"))
                arguments.append(in::string(argument, "argument"));
            result.append(out::orNull(LaunchArguments::showPath(arguments)));
        }
        return result;
    }
    if (input.contains("outputPresentation")) {
        static const QStringList names = {"fullscreen", "window", "off"};
        for (const QJsonObject &row : rows("outputPresentation")) {
            const qsizetype requested = names.indexOf(in::string(row["requested"], "requested"));
            if (requested < 0)
                throw InputError{"requested: not fullscreen, window or off"};
            result.append(
                names[qsizetype(effectivePresentation(OutputPresentation(requested), in::mode(row["mode"])))]);
        }
        return result;
    }
    if (input.contains("droppedFile")) {
        for (const QJsonObject &row : rows("droppedFile")) {
            const DroppedFile kind =
                classifyDroppedFile(in::string(row["file"], "file"), in::boolean(row["isFolder"], "isFolder"),
                                    in::boolean(row["isVideo"], "isVideo"));
            result.append(kind == DroppedFile::clip ? "clip" : kind == DroppedFile::movie ? "movie" : "none");
        }
        return result;
    }
    if (input.contains("nearestPoint")) {
        for (const QJsonObject &row : rows("nearestPoint")) {
            const auto point = numbers(row["point"], 2);
            QList<QRectF> rects;
            for (const QJsonValue &rect : in::array(row["rects"], "rects")) {
                const auto values = numbers(rect, 4);
                rects.append(QRectF(values[0], values[1], values[2], values[3]));
            }
            const auto nearest = ScreenGeometry::nearestPoint(QPointF(point[0], point[1]), rects);
            result.append(nearest ? QJsonValue(QJsonArray{nearest->x(), nearest->y()}) : QJsonValue());
        }
        return result;
    }
    if (input.contains("textTail")) {
        for (const QJsonObject &row : rows("textTail")) {
            result.append(onDisk([&](const Disk &disk) -> QJsonValue {
                const QString file = disk.root + "/today.log";
                if (const auto text = in::present(row["text"]))
                    disk.write(*text, file);
                const qint64 count = in::integer(row["count"], "count");
                const auto maxBytes = in::present(row["maxBytes"]);
                return QJsonArray::fromStringList(
                    maxBytes ? TextTail::lastLines(file, count, in::integer(*maxBytes, "maxBytes"))
                             : TextTail::lastLines(file, count));
            }));
        }
        return result;
    }
    if (input.contains("timingStats")) {
        for (const QJsonValue &list : in::array(input["timingStats"], "timingStats"))
            result.append(stats(TimingStats::of(numbers(list, std::nullopt))));
        return result;
    }
    if (input.contains("recentTimings")) {
        const QJsonObject fields = in::object(input["recentTimings"], "recentTimings");
        RecentTimings recent(size_t(in::integer(fields["capacity"], "capacity")));
        for (const double value : numbers(fields["record"], std::nullopt))
            recent.record(value);
        return QJsonObject{{"values", doubles(recent.values())}, {"stats", stats(recent.stats())}};
    }
    if (input.contains("stressRun")) {
        const QJsonObject fields = in::object(input["stressRun"], "stressRun");
        auto run = StressRun::make(in::integer(fields["total"], "total"), in::mode(fields["mode"]));
        if (!run)
            return QJsonValue();
        for (const QJsonValue &step : in::array(fields["steps"], "steps")) {
            const auto [tag, payload] = in::tagged(step, "step");
            if (tag == QLatin1String("record"))
                run->record(in::number(payload, "record"));
            else if (tag == QLatin1String("count"))
                run->count();
            else if (tag == QLatin1String("stop"))
                run->stop();
            else
                throw InputError{"step \"" + tag + "\" unknown"};
        }
        return QJsonObject{{"total", run->total()},
                           {"done", run->done()},
                           {"running", run->running()},
                           {"timings", doubles(run->timings())},
                           {"stats", stats(run->stats())}};
    }
    throw InputError{"misc: no known family"};
}

// --- preflight, cheatsheet, checkreport, mcp, update (VectorToolRunners) ---

static QJsonArray lines(const QString &text)
{
    return QJsonArray::fromStringList(text.split('\n'));
}

// A cue finding carries `cue`; show-level ones leave it out.
static QJsonArray findings(const std::vector<Finding> &list)
{
    QJsonArray result;
    for (const Finding &finding : list) {
        QJsonObject fields{{"severity", severityName(finding.severity)},
                           {"kind", Finding::kindName(finding.kind)},
                           {"detail", finding.detail}};
        if (finding.cueIndex)
            fields["cue"] = *finding.cueIndex;
        result.append(fields);
    }
    return result;
}

static Clip clip(const QJsonValue &value)
{
    const QJsonObject fields = in::object(value, "clip");
    Clip clip{in::string(fields["file"], "file")};
    if (const auto end = in::present(fields["plannedEnd"]))
        clip.plannedEndS = in::number(*end, "plannedEnd");
    if (const auto tail = in::present(fields["tail"]))
        clip.tailS = in::number(*tail, "tail");
    return clip;
}

// Fields left out keep ClipProbe's defaults: an empty object is a file that does not exist.
static ClipProbe probe(const QJsonValue &value)
{
    const QJsonObject fields = in::object(value, "probe");
    const auto flag = [&](const char *key) {
        const auto found = in::present(fields[key]);
        return found && in::boolean(*found, key);
    };
    const auto number = [&](const char *key) {
        const auto found = in::present(fields[key]);
        return found ? in::number(*found, key) : 0.0;
    };
    const auto whole = [&](const char *key) {
        const auto found = in::present(fields[key]);
        return found ? int(in::integer(*found, key)) : 0;
    };
    ClipProbe probe;
    probe.exists = flag("exists");
    probe.playable = flag("playable");
    probe.width = whole("width");
    probe.height = whole("height");
    probe.fps = number("fps");
    if (const auto codec = in::present(fields["codec"]))
        probe.codec = in::string(*codec, "codec");
    probe.duration = number("duration");
    probe.hasVideo = flag("hasVideo");
    probe.hasAudio = flag("hasAudio");
    return probe;
}

static Probes probes(const QJsonValue &value)
{
    Probes result;
    if (!in::present(value))
        return result;
    const QJsonObject entries = in::object(value, "probes");
    for (auto entry = entries.begin(); entry != entries.end(); ++entry)
        result[in::url(entry.key())] = probe(entry.value());
    return result;
}

static std::set<QString> urls(const QJsonValue &value)
{
    std::set<QString> result;
    for (const QJsonValue &entry : value.isUndefined() ? QJsonArray() : in::array(value, "paths"))
        result.insert(in::url(entry));
    return result;
}

// null, { "image": path } or { "loop": path }.
static std::optional<LogoFile> logoFile(const QJsonValue &value)
{
    if (!in::present(value))
        return std::nullopt;
    const auto [tag, path] = in::tagged(value, "logo");
    if (tag == QLatin1String("image"))
        return LogoFile{LogoFile::Kind::image, in::url(path)};
    if (tag == QLatin1String("loop"))
        return LogoFile{LogoFile::Kind::loop, in::url(path)};
    throw InputError{"logo \"" + tag + "\": not image or loop"};
}

// null or { "name"?, "image" | "loop": path }.
static std::optional<Picture> picture(const QJsonValue &value)
{
    if (!in::present(value))
        return std::nullopt;
    QJsonObject fields = in::object(value, "picture");
    const auto name = in::present(fields.take("name"));
    const auto file = logoFile(fields);
    if (!file)
        throw InputError{"picture: no file"};
    return Picture{name ? in::string(*name, "name") : QString(), *file, PictureSource::defaultSet};
}

// Fields left out keep SystemProbe's defaults, a projector among them.
static SystemProbe systemProbe(const QJsonValue &value)
{
    const QJsonObject fields = in::object(value, "system");
    SystemProbe probe;
    const auto flag = [&](const char *key, bool &target) {
        if (const auto found = in::present(fields[key]))
            target = in::boolean(*found, key);
    };
    const auto text = [&](const char *key, QString &target) {
        if (const auto found = in::present(fields[key]))
            target = in::string(*found, key);
    };
    flag("projector", probe.projector);
    text("projectorName", probe.projectorName);
    flag("mirrored", probe.mirrored);
    if (const auto rate = in::present(fields["refreshHz"]))
        probe.refreshHz = in::number(*rate, "refreshHz");
    if (const auto rates = in::present(fields["availableHz"]))
        probe.availableHz = numbers(*rates, std::nullopt);
    flag("onBattery", probe.onBattery);
    flag("spansDisplays", probe.spansDisplays);
    text("soundDevice", probe.soundDevice);
    flag("soundToDisplay", probe.soundToDisplay);
    return probe;
}

static QJsonValue preflight(const QJsonObject &input)
{
    QJsonArray result;
    if (input.contains("clip")) {
        for (const QJsonValue &row : in::array(input["clip"], "clip")) {
            const QJsonObject fields = in::object(row, "clip row");
            result.append(findings(Preflight::evaluate(clip(fields["clip"]), probe(fields["probe"]))));
        }
        return result;
    }
    if (input.contains("cues")) {
        const std::vector<Cue> cues = in::cues(input["cues"]);
        std::vector<std::optional<LogoFile>> logos;
        for (const QJsonValue &logo : input.contains("logos") ? in::array(input["logos"], "logos") : QJsonArray())
            logos.push_back(logoFile(logo));
        const std::vector<Finding> found = Preflight::evaluate(cues, probes(input["probes"]), logos);
        QJsonArray convertible;
        for (const QString &file : Conversion::candidates(cues, found))
            convertible.append(out::path(file));
        return QJsonObject{{"findings", findings(found)}, {"convertible", convertible}};
    }
    if (input.contains("pictures")) {
        std::vector<std::optional<Picture>> pictures;
        for (const QJsonValue &entry : in::array(input["pictures"], "pictures"))
            pictures.push_back(picture(entry));
        const std::set<QString> images = urls(input["images"]);
        const std::set<QString> failed = urls(input["failedLoops"]);
        const Probes probed = probes(input["probes"]);
        QJsonArray showable;
        for (const int number : Preflight::showable(pictures, images, probed, failed))
            showable.append(number);
        return QJsonObject{{"findings", findings(Preflight::evaluate(pictures, images, probed, failed))},
                           {"showable", showable}};
    }
    if (input.contains("system")) {
        for (const QJsonValue &row : in::array(input["system"], "system"))
            result.append(findings(Preflight::evaluate(systemProbe(row))));
        return result;
    }
    if (input.contains("recommendedRate")) {
        for (const QJsonValue &list : in::array(input["recommendedRate"], "recommendedRate"))
            result.append(out::orNull(Preflight::recommendedRate(numbers(list, std::nullopt))));
        return result;
    }
    throw InputError{"preflight: no clip, cues, pictures, system or recommendedRate"};
}

// KeyChord.label as Swift writes it (Cmd, Opt): the vectors pin the cheat sheet with the Mac's key names.
static QString swiftLabel(const KeyChord &chord, Lang lang)
{
    static const QHash<QString, QString> shared = {
        {"Left", "←"},         {"Right", "→"},           {"Up", "↑"}, {"Down", "↓"}, {"Escape", "Esc"},
        {"PageUp", "Page Up"}, {"PageDown", "Page Down"}};
    static const QHash<QString, QString> hu = {{"Space", "Szóköz"},
                                               {"KeypadEnter", "Num Enter"},
                                               {"KeypadPlus", "Num +"},
                                               {"KeypadMinus", "Num -"},
                                               {"Delete", "Törlés"}};
    static const QHash<QString, QString> en = {
        {"KeypadEnter", "Keypad Enter"}, {"KeypadPlus", "Keypad +"}, {"KeypadMinus", "Keypad -"}};
    const QHash<QString, QString> &names = lang == Lang::hu ? hu : en;
    QString key = names.value(chord.key, shared.value(chord.key));
    if (key.isEmpty() && chord.key.startsWith(QLatin1String("Num")))
        key = (lang == Lang::hu ? "Num " : "Keypad ") + chord.key.mid(3);
    return KeyChord(key.isEmpty() ? chord.key : key, chord.modifiers).name();
}

// keymap.json content read as KeyMap(json:) does, null for the default map.
static QJsonValue cheatSheet(const QJsonObject &input)
{
    const auto content = in::present(input["keymap"]);
    const KeyMap keyMap = content ? KeyMap(QJsonDocument(in::object(*content, "keymap")).toJson(QJsonDocument::Compact))
                                  : KeyMap::standard();
    const QString name = in::string(input["lang"], "lang");
    if (name != QLatin1String("hu") && name != QLatin1String("en"))
        throw InputError{"lang: not hu or en"};
    const Lang lang = name == QLatin1String("hu") ? Lang::hu : Lang::en;
    QJsonArray sections;
    for (const CheatSheet::Section &section : CheatSheet::sections(keyMap, lang, swiftLabel)) {
        QJsonArray rows;
        for (const CheatSheet::Row &row : section.rows)
            rows.append(QJsonObject{{"label", row.label}, {"keys", QJsonArray::fromStringList(row.keys)}});
        sections.append(QJsonObject{{"title", section.title}, {"rows", rows}});
    }
    return QJsonObject{{"sections", sections}, {"html", lines(CheatSheet::html(keyMap, lang, swiftLabel))}};
}

// { "severity", "kind", "cue"?, "detail"? }.
static Finding findingInput(const QJsonValue &value)
{
    const QJsonObject fields = in::object(value, "finding");
    Finding finding;
    const QString severity = in::string(fields["severity"], "severity");
    const QString kind = in::string(fields["kind"], "kind");
    int matches = 0;
    for (const Severity candidate : {Severity::ok, Severity::warn, Severity::block}) {
        if (severityName(candidate) == severity) {
            finding.severity = candidate;
            ++matches;
        }
    }
    for (int index = 0; index <= int(Finding::lastKind); ++index) {
        if (Finding::kindName(Finding::Kind(index)) == kind) {
            finding.kind = Finding::Kind(index);
            ++matches;
        }
    }
    if (matches != 2)
        throw InputError{"finding: unknown severity or kind"};
    if (const auto cue = in::present(fields["cue"]))
        finding.cueIndex = int(in::integer(*cue, "cue"));
    if (const auto detail = in::present(fields["detail"]))
        finding.detail = in::string(*detail, "detail");
    return finding;
}

static QJsonValue checkReport(const QJsonObject &input)
{
    if (input.contains("arguments")) {
        QJsonArray result;
        for (const QJsonValue &list : in::array(input["arguments"], "arguments")) {
            QStringList arguments;
            for (const QJsonValue &argument : in::array(list, "arguments"))
                arguments.append(in::string(argument, "argument"));
            const CheckCommand command = CheckCommand::parse(arguments);
            switch (command.kind) {
            case CheckCommand::Kind::app:
                result.append("app");
                break;
            case CheckCommand::Kind::check:
                result.append(QJsonObject{{"check", command.path}});
                break;
            case CheckCommand::Kind::mcp:
                result.append("mcp");
                break;
            case CheckCommand::Kind::usage:
                result.append("usage");
                break;
            }
        }
        return result;
    }
    if (input.contains("usage")) {
        return QJsonObject{{"text", lines(CheckCommand::usage(in::string(input["usage"], "usage")))},
                           {"exitCode", CheckCommand::usageExitCode}};
    }
    if (input.contains("report")) {
        const QJsonObject fields = in::object(input["report"], "report");
        const QString show = in::string(fields["show"], "show");
        std::vector<Finding> found;
        for (const QJsonValue &entry :
             fields.contains("findings") ? in::array(fields["findings"], "findings") : QJsonArray())
            found.push_back(findingInput(entry));
        const CheckReport report =
            fields.contains("error")
                ? CheckReport::failed(show, in::string(fields["error"], "error"))
                : CheckReport(show, in::string(fields["title"], "title"),
                              fields.contains("cues") ? in::cues(fields["cues"]) : std::vector<Cue>(), found);
        return QJsonObject{{"exitCode", report.exitCode()},
                           {"json", lines(report.json().normalized(QString::NormalizationForm_C))}};
    }
    throw InputError{"checkreport: no arguments, usage or report"};
}

// A server named Player 9.8.7; its check loads the show read only and reports no findings, its trash is $ROOT/Trash.
static QJsonValue mcp(const QJsonObject &input, const Disk &disk)
{
    disk.create(input["files"]);
    const QString base = disk.root;
    // NFC, as Foundation hands back file names decomposed.
    const auto mapped = [&](QString text) {
        return text.replace(base, QLatin1String("$ROOT")).normalized(QString::NormalizationForm_C);
    };
    std::optional<QString> format = QStringLiteral("# Show files");
    if (input.contains("showFileFormat")) {
        const auto text = in::present(input["showFileFormat"]);
        format = text ? std::optional(in::string(*text, "showFileFormat")) : std::nullopt;
    }
    std::optional<QStringList> open = QStringList();
    if (input.contains("open")) {
        const auto list = in::present(input["open"]);
        open = list ? std::optional(QStringList()) : std::nullopt;
        for (const QJsonValue &path : list ? in::array(*list, "open") : QJsonArray())
            open->append(disk.path(path, "open"));
    }
    const auto openShow = in::present(input["openShow"]);
    const std::optional<QString> showPath = openShow ? std::optional(disk.path(*openShow, "openShow")) : std::nullopt;
    QStringList log;
    MCPServer server;
    server.name = QStringLiteral("Player");
    server.version = QStringLiteral("9.8.7");
    server.showFileFormat = [&] { return format; };
    server.check = [](const QString &path) {
        try {
            const ShowDocument document = ShowDocument::loadReadOnly(path);
            return CheckReport(path, document.title(), document.cues(), {});
        } catch (const ShowError &error) {
            return CheckReport::failed(path, error.description());
        }
    };
    server.openFiles = [&] { return showPath ? std::optional(MCPServer::showFiles(showPath)) : open; };
    server.trash = [&](const QString &file) {
        const QString target = base + "/Trash/" + paths::fileName(file);
        if (!QDir().mkpath(base + "/Trash") || !QFile::rename(file, target))
            throw WriteError{"cannot move " + file + " to the trash"};
        return std::optional(target);
    };
    server.log = [&](const QString &line) { log.append(mapped(line)); };
    QJsonArray replies;
    for (const QJsonValue &step : in::array(input["steps"], "steps")) {
        QString line = step.isString()
                           ? step.toString()
                           : QString::fromUtf8(QJsonDocument(in::object(step, "step")).toJson(QJsonDocument::Compact));
        const std::optional<QString> reply = server.handle(line.replace(QLatin1String("$ROOT"), base));
        if (reply && reply->contains('\n'))
            throw InputError{"a reply spans lines"};
        replies.append(reply ? QJsonValue(mapped(*reply)) : QJsonValue());
    }
    QJsonObject result{{"replies", replies}, {"log", QJsonArray::fromStringList(log)}, {"tree", disk.tree()}};
    if (input.contains("read")) {
        QJsonObject read;
        for (const QJsonValue &path : in::array(input["read"], "read")) {
            QJsonArray content;
            for (const QJsonValue &line : disk.lines(disk.path(path, "read")))
                content.append(mapped(line.toString()));
            read[disk.out(disk.path(path, "read"))] = content;
        }
        result["read"] = read;
    }
    return result;
}

static QJsonValue update(const QJsonObject &input)
{
    const auto version = [](const QJsonValue &value) {
        const auto parsed = AppVersion::parse(in::string(value, "version"));
        if (!parsed)
            throw InputError{value.toString() + ": no version"};
        return *parsed;
    };
    QJsonArray result;
    if (input.contains("versions")) {
        for (const QJsonValue &text : in::array(input["versions"], "versions")) {
            const auto parsed = AppVersion::parse(in::string(text, "version"));
            result.append(parsed ? QJsonValue(parsed->description()) : QJsonValue());
        }
        return result;
    }
    if (input.contains("compare")) {
        for (const QJsonValue &pair : in::array(input["compare"], "compare")) {
            const QJsonArray versions = in::array(pair, "pair");
            if (versions.size() != 2)
                throw InputError{"pair: not two versions"};
            const AppVersion a = version(versions[0]);
            const AppVersion b = version(versions[1]);
            result.append(a < b ? "<" : a == b ? "=" : ">");
        }
        return result;
    }
    if (input.contains("release")) {
        const QJsonObject fields = in::object(input["release"], "release");
        const QJsonValue body = fields["body"];
        const QByteArray data = body.isString() ? body.toString().toUtf8() : QString(flat(body)).toUtf8();
        const AppVersion running = version(fields["running"]);
        const auto outcome = [&](Update::Platform platform) -> QJsonValue {
            try {
                const Update::Verdict verdict = Update::verdict(running, Update::release(data, platform));
                if (!verdict)
                    return "upToDate";
                return QJsonObject{
                    {"available", QJsonObject{{"version", verdict->first.description()}, {"url", verdict->second}}}};
            } catch (const Update::Failure &failure) {
                return QJsonObject{{"failure", failure.name()}};
            }
        };
        return QJsonObject{{"mac", outcome(Update::Platform::mac)}, {"windows", outcome(Update::Platform::windows)}};
    }
    throw InputError{"update: no versions, compare or release"};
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
    if (module == QLatin1String("document"))
        return onDisk([&](const Disk &disk) { return document(input, disk); });
    if (module == QLatin1String("loader"))
        return onDisk([&](const Disk &disk) { return loader(input, disk); });
    if (module == QLatin1String("slots"))
        return pictureSlots(input);
    if (module == QLatin1String("recovery"))
        return recovery(input);
    if (module == QLatin1String("clock"))
        return clock(input);
    if (module == QLatin1String("displayroles"))
        return displayRoles(input);
    if (module == QLatin1String("misc"))
        return misc(input);
    if (module == QLatin1String("preflight"))
        return preflight(input);
    if (module == QLatin1String("cheatsheet"))
        return cheatSheet(input);
    if (module == QLatin1String("checkreport"))
        return checkReport(input);
    if (module == QLatin1String("mcp"))
        return onDisk([&](const Disk &disk) { return mcp(input, disk); });
    if (module == QLatin1String("update"))
        return update(input);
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

static const QStringList modules = {"showstate", "keymap",     "models",      "document",     "loader",
                                    "slots",     "recovery",   "clock",       "displayroles", "misc",
                                    "preflight", "cheatsheet", "checkreport", "mcp",          "update"};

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

// --- mcp.json through the real binary's stdin: `Subito --mcp`, natively, or SUBITO_EXE under Wine ---

static QJsonArray mcpCases()
{
    QFile file(qEnvironmentVariable("SUBITO_VECTORS", QStringLiteral(SUBITO_VECTORS)) + "/mcp.json");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object()["cases"].toArray();
}

// The binary has its own name, version and hooks, so a case that reaches a hook the vectors fake is left out.
void TestVectors::mcpThroughTheApp_data()
{
    QTest::addColumn<QJsonObject>("entry");
    const QJsonArray cases = mcpCases();
    QVERIFY2(!cases.isEmpty(), "mcp.json: no cases");
    for (const QJsonValue &value : cases) {
        const QJsonObject entry = value.toObject();
        const QJsonObject input = entry["input"].toObject();
        bool hooked = input.contains("showFileFormat") || input.contains("open") || input.contains("openShow");
        for (const QJsonValue &line : entry["expected"].toObject()["log"].toArray())
            hooked = hooked || line.toString().contains(": written") || line.toString().contains(": check ");
        if (!hooked)
            QTest::newRow(qPrintable(entry["name"].toString())) << entry;
    }
}

void TestVectors::mcpThroughTheApp()
{
    QFETCH(QJsonObject, entry);
    const QString app = qEnvironmentVariable("SUBITO_EXE", QStringLiteral(SUBITO_APP));
    QVERIFY2(QFileInfo::exists(app), qPrintable("no app at " + app));
    const QString label = "mcp.json through " + paths::fileName(app) + ", case \"" + entry["name"].toString() + '"';
    QJsonValue computed;
    try {
        computed = onDisk([&](const Disk &disk) {
            const QJsonObject input = entry["input"].toObject();
            disk.create(input["files"]);
            const auto mapped = [&](QString text) {
                return text.replace(disk.root, QLatin1String("$ROOT")).normalized(QString::NormalizationForm_C);
            };
            // The vectors' server is Player 9.8.7.
            const QString name = QStringLiteral(SUBITO_APP_NAME);
            const auto named = [&](QString text) {
                return mapped(text)
                    .replace("\"version\":\"" + QStringLiteral(SUBITO_APP_VERSION) + '"', "\"version\":\"9.8.7\"")
                    .replace(name, QLatin1String("Player"))
                    .replace(name.toLower(), QLatin1String("player"));
            };
            QByteArray requests;
            for (const QJsonValue &step : in::array(input["steps"], "steps")) {
                QString line =
                    step.isString()
                        ? step.toString()
                        : QString::fromUtf8(QJsonDocument(in::object(step, "step")).toJson(QJsonDocument::Compact));
                requests += line.replace(QLatin1String("$ROOT"), disk.root).toUtf8() + '\n';
            }
            QProcess process;
            process.start(app, {"--mcp"});
            if (!process.waitForStarted(30000))
                throw InputError{"cannot start " + app + ": " + process.errorString()};
            process.write(requests);
            process.closeWriteChannel();
            if (!process.waitForFinished(120000) || process.exitCode() != 0)
                throw InputError{app + " --mcp did not end with 0: " + process.errorString()};
            QStringList lines = QString::fromUtf8(process.readAllStandardOutput()).split('\n');
            if (lines.last().isEmpty())
                lines.removeLast();
            // Steps without a reply are null in the vectors; the binary just writes nothing for them.
            QJsonArray replies;
            for (const QJsonValue &expected : entry["expected"].toObject()["replies"].toArray())
                replies.append(expected.isNull() || lines.isEmpty() ? QJsonValue()
                                                                    : QJsonValue(named(lines.takeFirst())));
            for (const QString &extra : lines)
                replies.append(named(extra));
            // stderr carries timestamped log lines; anything else there (Wine's own) is not the server's.
            static const QRegularExpression logged(R"(^\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{3} (mcp .*)$)");
            QJsonArray log;
            for (const QString &line : QString::fromUtf8(process.readAllStandardError()).split('\n')) {
                const QRegularExpressionMatch match = logged.match(line);
                if (match.hasMatch())
                    log.append(mapped(match.captured(1)));
            }
            QJsonObject result{{"replies", replies}, {"log", log}, {"tree", disk.tree()}};
            if (input.contains("read")) {
                QJsonObject read;
                for (const QJsonValue &path : in::array(input["read"], "read")) {
                    QJsonArray content;
                    for (const QJsonValue &line : disk.lines(disk.path(path, "read")))
                        content.append(mapped(line.toString()));
                    read[disk.out(disk.path(path, "read"))] = content;
                }
                result["read"] = read;
            }
            return QJsonValue(result);
        });
    } catch (const InputError &error) {
        QFAIL(qPrintable(label + ": " + error.description));
    }
    if (const auto found = difference(entry["expected"], computed, "expected")) {
        QFAIL(qPrintable(label + ": " + found->path + " is " + found->stored + " in the file, the app gives " +
                         found->computed));
    }
}

QTEST_GUILESS_MAIN(TestVectors)
#include "tst_vectors.moc"
