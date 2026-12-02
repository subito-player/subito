#pragma once

#include "lang.h"
#include "showstate.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <optional>
#include <utility>
#include <vector>

struct Modifier
{
    enum : unsigned { shift = 1, option = 2, command = 4, control = 8 };
};

struct KeyChord
{
    static const QStringList namedKeys;

    QString key;
    // Modifier bits.
    unsigned modifiers = 0;

    KeyChord(const QString &key, unsigned modifiers = 0);
    static std::optional<KeyChord> parse(const QString &text);

    // Ctrl, Cmd, Opt, Shift: one spelling per chord, and keymap.json reads it back.
    QString name() const;
    // For people on Windows: Ctrl for Cmd and Ctrl, Alt for Opt, arrows as symbols, names in the operator's language.
    QString label(Lang lang) const;
    bool operator==(const KeyChord &other) const;
};

struct KeyAction
{
    enum class Kind { command, toggleAdvanced };
    Kind kind = Kind::command;
    Command command;

    static KeyAction of(const Command &command) { return {Kind::command, command}; }
    static KeyAction advanced() { return {Kind::toggleAdvanced}; }
    bool operator==(const KeyAction &other) const { return kind == other.kind && command == other.command; }
};

struct KeyMapError
{
    enum class Kind { invalidJSON, unreadable, unsupportedFormat, unknownChord, unknownAction, shiftedKey, noGo };
    Kind kind = Kind::noGo;
    // invalidJSON and unreadable: the message; the others: the chord as written.
    QString text;
    // unknownAction: the action; shiftedKey: the chord that matches.
    QString detail;
    qint64 format = 0;

    QString description() const;
};

class KeyMap
{
public:
    static constexpr qint64 format = 1;
    static const char *const defaultJSON;
    static const KeyMap &standard();

    // Throws KeyMapError.
    explicit KeyMap(const QByteArray &json);
    // A broken file, or one without GO, falls back to the default map, so the show keys always work.
    static std::pair<KeyMap, std::optional<KeyMapError>> load(const QString &path);
    // A missing file, or one with the v0.2 default keys, gets the current default; throws WriteError.
    static bool installDefault(const QString &path);

    // Every bound action once, in no particular order.
    std::vector<KeyAction> actions() const;
    std::vector<KeyChord> chords(const KeyAction &action) const;
    // Slots no key reaches; a customised keymap.json is never rewritten, so the app says so instead.
    std::vector<qint64> slotsWithoutKeys() const;
    // Stray Shift/Option falls to the plain binding, never an arm-by-number one (Opt+Shift+4 is a screenshot).
    std::optional<KeyAction> action(const KeyChord &chord) const;
    // The same bindings in any order.
    bool operator==(const KeyMap &other) const;

private:
    std::vector<std::pair<KeyChord, KeyAction>> m_bindings;
};
