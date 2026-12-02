#include "keymap.h"

#include "paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextBoundaryFinder>
#include <QtAlgorithms>
#include <algorithm>
#include <cmath>
#include <tuple>

const QStringList KeyChord::namedKeys = {
    "Enter", "KeypadEnter", "Space",      "Left",        "Right",  "Up",       "Down", "Home", "End",  "Escape",
    "Tab",   "Delete",      "KeypadPlus", "KeypadMinus", "PageUp", "PageDown", "F1",   "F2",   "F3",   "F4",
    "F5",    "F6",          "F7",         "F8",          "F9",     "F10",      "F11",  "F12",  "Num0", "Num1",
    "Num2",  "Num3",        "Num4",       "Num5",        "Num6",   "Num7",     "Num8", "Num9",
};

// Swift counts characters, not UTF-16 units: "é" written decomposed is still one key.
static int characters(const QString &text)
{
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    int count = 0;
    while (finder.toNextBoundary() > 0)
        ++count;
    return count;
}

KeyChord::KeyChord(const QString &key, unsigned modifiers)
    : key(characters(key) == 1 ? key.toUpper() : key), modifiers(modifiers)
{}

std::optional<KeyChord> KeyChord::parse(const QString &text)
{
    static const QHash<QString, unsigned> modifierNames = {
        {"Shift", Modifier::shift}, {"Opt", Modifier::option}, {"Cmd", Modifier::command}, {"Ctrl", Modifier::control}};
    QStringList parts = text.split('+');
    const QString key = parts.takeLast();
    if (characters(key) != 1 && !namedKeys.contains(key))
        return std::nullopt;
    unsigned modifiers = 0;
    for (const QString &name : parts) {
        if (!modifierNames.contains(name))
            return std::nullopt;
        modifiers |= modifierNames.value(name);
    }
    return KeyChord(key, modifiers);
}

QString KeyChord::name() const
{
    QString result;
    const std::pair<unsigned, const char *> order[] = {{Modifier::control, "Ctrl+"},
                                                       {Modifier::command, "Cmd+"},
                                                       {Modifier::option, "Opt+"},
                                                       {Modifier::shift, "Shift+"}};
    for (const auto &[modifier, prefix] : order) {
        if (modifiers & modifier)
            result += QLatin1String(prefix);
    }
    return result + key;
}

QString KeyChord::label(Lang lang) const
{
    // "Delete" is the Mac's backspace key, the same key here.
    static const QHash<QString, QString> shared = {
        {"Left", "←"},
        {"Right", "→"},
        {"Up", "↑"},
        {"Down", "↓"},
        {"Escape", "Esc"},
        {"PageUp", "Page Up"},
        {"PageDown", "Page Down"},
        {"Delete", "Backspace"},
    };
    static const QHash<QString, QString> hungarian = {
        {"Space", "Szóköz"}, {"KeypadEnter", "Num Enter"}, {"KeypadPlus", "Num +"}, {"KeypadMinus", "Num -"}};
    static const QHash<QString, QString> english = {
        {"KeypadEnter", "Keypad Enter"}, {"KeypadPlus", "Keypad +"}, {"KeypadMinus", "Keypad -"}};
    const QHash<QString, QString> &names = lang == Lang::hu ? hungarian : english;
    QString text = names.value(key, shared.value(key, key));
    if (key.startsWith(QLatin1String("Num")) && key.size() == 4)
        text = (lang == Lang::hu ? QStringLiteral("Num ") : QStringLiteral("Keypad ")) + key.back();
    QString result;
    if (modifiers & (Modifier::control | Modifier::command))
        result += QLatin1String("Ctrl+");
    if (modifiers & Modifier::option)
        result += QLatin1String("Alt+");
    if (modifiers & Modifier::shift)
        result += QLatin1String("Shift+");
    return result + text;
}

bool KeyChord::operator==(const KeyChord &other) const
{
    return modifiers == other.modifiers &&
           key.normalized(QString::NormalizationForm_C) == other.key.normalized(QString::NormalizationForm_C);
}

// Plain keys before keypad ones, then fewer modifiers, so the main key leads wherever one is shown.
static auto order(const KeyChord &chord)
{
    const bool keypad = chord.key.startsWith(QLatin1String("Keypad")) || chord.key.startsWith(QLatin1String("Num"));
    QStringList names;
    for (const auto &[modifier, name] : {std::pair<unsigned, const char *>{Modifier::shift, "shift"},
                                         {Modifier::option, "option"},
                                         {Modifier::command, "command"},
                                         {Modifier::control, "control"}}) {
        if (chord.modifiers & modifier)
            names.append(QLatin1String(name));
    }
    names.sort();
    // Swift orders strings by NFC scalars.
    const QList<uint> scalars = chord.key.normalized(QString::NormalizationForm_C).toUcs4();
    return std::make_tuple(keypad ? 1 : 0, qPopulationCount(chord.modifiers), names.join(QString()),
                           std::vector<uint>(scalars.begin(), scalars.end()));
}

QString KeyMapError::description() const
{
    switch (kind) {
    case Kind::invalidJSON:
        return "keymap.json is not valid: " + text;
    case Kind::unreadable:
        return "keymap.json cannot be read: " + text;
    case Kind::unsupportedFormat:
        return QStringLiteral("keymap.json uses format %1, but this version only reads format %2. Update the app.")
            .arg(format)
            .arg(KeyMap::format);
    case Kind::unknownChord:
        return "keymap.json: unknown key \"" + text + "\".";
    case Kind::unknownAction:
        return "keymap.json: \"" + text + "\" has an unknown action \"" + detail + "\".";
    case Kind::shiftedKey:
        return "keymap.json: \"" + text + "\" needs Shift on a US keyboard; write \"" + detail + "\" instead.";
    case Kind::noGo:
        break;
    }
    return QStringLiteral("keymap.json has no key for GO.");
}

const char *const KeyMap::defaultJSON = R"({
  "format": 1,
  "keys": {
    "Enter": "go",
    "KeypadEnter": "go",
    "Space": "playPause",
    "B": "black",
    "L": "logo1",
    "Shift+L": "logo2",
    "Left": "seek:-5",
    "Right": "seek:5",
    "Shift+Left": "seek:-30",
    "Shift+Right": "seek:30",
    "Opt+Left": "park:-5",
    "Opt+Right": "park:5",
    "Opt+Shift+Left": "park:-30",
    "Opt+Shift+Right": "park:30",
    "Up": "armPrevious",
    "KeypadMinus": "armPrevious",
    "Down": "armNext",
    "KeypadPlus": "armNext",
    "0": "arm:0",
    "1": "arm:1",
    "2": "arm:2",
    "3": "arm:3",
    "4": "arm:4",
    "5": "arm:5",
    "6": "arm:6",
    "7": "arm:7",
    "8": "arm:8",
    "9": "arm:9",
    "Num1": "slot:1",
    "Num2": "slot:2",
    "Num3": "slot:3",
    "Num4": "slot:4",
    "Num5": "slot:5",
    "Num6": "slot:6",
    "Home": "restart",
    "M": "mute",
    "Ctrl+Opt+D": "advanced"
  }
})";

// The v0.2 default, without slots; a keymap.json still holding it gets the current default.
static const char *const v02DefaultJSON = R"({
  "format": 1,
  "keys": {
    "Enter": "go",
    "KeypadEnter": "go",
    "Space": "playPause",
    "B": "black",
    "L": "logo1",
    "Shift+L": "logo2",
    "Left": "seek:-5",
    "Right": "seek:5",
    "Shift+Left": "seek:-30",
    "Shift+Right": "seek:30",
    "Opt+Left": "park:-5",
    "Opt+Right": "park:5",
    "Opt+Shift+Left": "park:-30",
    "Opt+Shift+Right": "park:30",
    "Up": "armPrevious",
    "KeypadMinus": "armPrevious",
    "Down": "armNext",
    "KeypadPlus": "armNext",
    "0": "arm:0",
    "1": "arm:1",
    "2": "arm:2",
    "3": "arm:3",
    "4": "arm:4",
    "5": "arm:5",
    "6": "arm:6",
    "7": "arm:7",
    "8": "arm:8",
    "9": "arm:9",
    "Home": "restart",
    "M": "mute",
    "Ctrl+Opt+D": "advanced"
  }
})";

const KeyMap &KeyMap::standard()
{
    // defaultJSON is pinned by the vectors, so parsing it cannot fail.
    static const KeyMap map(defaultJSON);
    return map;
}

// Swift's Int(String): ASCII digits with an optional sign, nothing around them (`$` would allow a final newline).
static std::optional<qint64> swiftInt(const QString &text)
{
    static const QRegularExpression pattern(QRegularExpression::anchoredPattern(QStringLiteral("[+-]?[0-9]+")));
    bool fits = false;
    const qint64 value = pattern.match(text).hasMatch() ? text.toLongLong(&fits) : 0;
    return fits ? std::optional(value) : std::nullopt;
}

// Swift's Double(String) for decimal text, its hex floats left out; out of range reads as 0 or infinity, as there.
static std::optional<double> swiftDouble(const QString &text)
{
    static const QRegularExpression pattern(
        QRegularExpression::anchoredPattern(QStringLiteral("[+-]?([0-9]+\\.?[0-9]*|\\.[0-9]+)([eE][+-]?[0-9]+)?")));
    return pattern.match(text).hasMatch() ? std::optional(text.toDouble()) : std::nullopt;
}

static std::optional<KeyAction> actionNamed(const QString &name)
{
    static const QHash<QString, KeyAction> plain = {
        {"go", KeyAction::of({Command::Kind::go})},
        {"playPause", KeyAction::of({Command::Kind::playPause})},
        {"black", KeyAction::of(Command::toggleCover(Cover::black()))},
        {"logo1", KeyAction::of(Command::toggleCover(Cover::logo(1)))},
        {"logo2", KeyAction::of(Command::toggleCover(Cover::logo(2)))},
        {"restart", KeyAction::of({Command::Kind::restartLive})},
        {"armNext", KeyAction::of({Command::Kind::armNext})},
        {"armPrevious", KeyAction::of({Command::Kind::armPrevious})},
        {"mute", KeyAction::of({Command::Kind::toggleMute})},
        {"advanced", KeyAction::advanced()},
    };
    if (plain.contains(name))
        return plain.value(name);
    const qsizetype colon = name.indexOf(':');
    const QString verb = name.left(std::max<qsizetype>(colon, 0));
    const QString value = name.mid(colon + 1);
    if (colon <= 0 || value.isEmpty())
        return std::nullopt;
    if (verb == QLatin1String("arm")) {
        if (const auto number = swiftInt(value))
            return KeyAction::of(Command::armNumber(*number));
    }
    if (verb == QLatin1String("slot")) {
        const auto number = swiftInt(value);
        if (!number || *number < 1 || *number > slotCount)
            return std::nullopt;
        return KeyAction::of(Command::toggleCover(Cover::logo(*number + logoCount)));
    }
    const auto seconds = swiftDouble(value);
    if (!seconds || !std::isfinite(*seconds))
        return std::nullopt;
    if (verb == QLatin1String("seek"))
        return KeyAction::of(Command::seekLive(*seconds));
    if (verb == QLatin1String("park"))
        return KeyAction::of(Command::parkArmed(*seconds));
    return std::nullopt;
}

KeyMap::KeyMap(const QByteArray &json)
{
    // The app reads keys unshifted, so "?" would never match: US layout, the character Shift makes to its key.
    static const QHash<QString, QString> shiftedKeys = {
        {"~", "`"},  {"!", "1"}, {"@", "2"},  {"#", "3"}, {"$", "4"}, {"%", "5"}, {"^", "6"},
        {"&", "7"},  {"*", "8"}, {"(", "9"},  {")", "0"}, {"_", "-"}, {"{", "["}, {"}", "]"},
        {"|", "\\"}, {":", ";"}, {"\"", "'"}, {"<", ","}, {">", "."}, {"?", "/"},
    };
    std::vector<std::pair<QString, QString>> keys;
    try {
        const json::Decoder root = json::Decoder::parse(json);
        // Header first so a newer format reports "update the app" instead of a parse error.
        const qint64 found = root.keyed()["format"].integer();
        if (found > format)
            throw KeyMapError{KeyMapError::Kind::unsupportedFormat, {}, {}, found};
        const json::Keyed body = root.keyed()["keys"].keyed();
        for (const QString &text : body.keys())
            keys.emplace_back(text, body[text].string());
    } catch (const json::DecodingError &error) {
        throw KeyMapError{KeyMapError::Kind::invalidJSON, error.description()};
    }
    for (const auto &[text, name] : keys) {
        const std::optional<KeyChord> chord = KeyChord::parse(text);
        if (!chord)
            throw KeyMapError{KeyMapError::Kind::unknownChord, text};
        if (shiftedKeys.contains(chord->key)) {
            const KeyChord use(shiftedKeys.value(chord->key), chord->modifiers | Modifier::shift);
            throw KeyMapError{KeyMapError::Kind::shiftedKey, text, use.name()};
        }
        const std::optional<KeyAction> action = actionNamed(name);
        if (!action)
            throw KeyMapError{KeyMapError::Kind::unknownAction, text, name};
        const auto bound = std::find_if(m_bindings.begin(), m_bindings.end(),
                                        [&](const auto &binding) { return binding.first == *chord; });
        if (bound != m_bindings.end())
            bound->second = *action;
        else
            m_bindings.emplace_back(*chord, *action);
    }
}

std::pair<KeyMap, std::optional<KeyMapError>> KeyMap::load(const QString &path)
{
    if (!QFileInfo::exists(path))
        return {standard(), std::nullopt};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {standard(), KeyMapError{KeyMapError::Kind::unreadable, file.errorString()}};
    try {
        const KeyMap map(file.readAll());
        if (map.chords(KeyAction::of({Command::Kind::go})).empty())
            return {standard(), KeyMapError{KeyMapError::Kind::noGo}};
        return {map, std::nullopt};
    } catch (const KeyMapError &error) {
        return {standard(), error};
    }
}

bool KeyMap::installDefault(const QString &path)
{
    if (QFileInfo::exists(path)) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return false;
        try {
            // Parsed like any map, so a v0.2 file with other spacing or key order still counts.
            static const KeyMap v02(v02DefaultJSON);
            if (!(KeyMap(file.readAll()) == v02))
                return false;
        } catch (const KeyMapError &) {
            return false;
        }
    } else if (!QDir().mkpath(paths::folder(path))) {
        throw WriteError{"cannot create " + paths::folder(path)};
    }
    const QByteArray data = QByteArray(defaultJSON) + '\n';
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        throw WriteError{file.errorString()};
    return true;
}

bool KeyMap::operator==(const KeyMap &other) const
{
    const auto contains = [](const KeyMap &map, const std::pair<KeyChord, KeyAction> &binding) {
        return std::find(map.m_bindings.begin(), map.m_bindings.end(), binding) != map.m_bindings.end();
    };
    return m_bindings.size() == other.m_bindings.size() &&
           std::all_of(m_bindings.begin(), m_bindings.end(),
                       [&](const auto &binding) { return contains(other, binding); });
}

std::vector<KeyAction> KeyMap::actions() const
{
    std::vector<KeyAction> list;
    for (const auto &[chord, action] : m_bindings) {
        if (std::find(list.begin(), list.end(), action) == list.end())
            list.push_back(action);
    }
    return list;
}

std::vector<KeyChord> KeyMap::chords(const KeyAction &action) const
{
    std::vector<KeyChord> list;
    for (const auto &[chord, bound] : m_bindings) {
        if (bound == action)
            list.push_back(chord);
    }
    std::sort(list.begin(), list.end(), [](const KeyChord &a, const KeyChord &b) { return order(a) < order(b); });
    return list;
}

std::vector<qint64> KeyMap::slotsWithoutKeys() const
{
    std::vector<qint64> list;
    for (qint64 slot = 1; slot <= slotCount; ++slot) {
        if (chords(KeyAction::of(Command::toggleCover(Cover::logo(slot + logoCount)))).empty())
            list.push_back(slot);
    }
    return list;
}

std::optional<KeyAction> KeyMap::action(const KeyChord &chord) const
{
    for (const unsigned extra :
         {0u, unsigned(Modifier::shift), unsigned(Modifier::option), unsigned(Modifier::shift | Modifier::option)}) {
        const KeyChord candidate(chord.key, chord.modifiers & ~extra);
        const auto bound = std::find_if(m_bindings.begin(), m_bindings.end(),
                                        [&](const auto &binding) { return binding.first == candidate; });
        if (bound == m_bindings.end())
            continue;
        if (bound->second.kind == KeyAction::Kind::command && bound->second.command.kind == Command::Kind::armNumber &&
            extra != 0)
            continue;
        return bound->second;
    }
    return std::nullopt;
}
