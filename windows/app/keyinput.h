#pragma once

#include "keymap.h"

#include <QString>
#include <Qt>
#include <optional>
#include <utility>

class QKeyEvent;

// One key press as Windows reports it; tst_app builds these from a Windows keyboard's codes.
struct KeyPress
{
    int key = 0;
    Qt::KeyboardModifiers modifiers;
    // Set-1 scan code, 0x100 for the extended ones, as Qt reports it on Windows; 0 elsewhere.
    quint32 scanCode = 0;
    // What the key types with no modifier on the active layout, so Shift+1 still reads "1".
    QString character;
    bool altGr = false;
    bool repeat = false;

    static KeyPress from(const QKeyEvent &event);
};

namespace KeyInput {

// Alt is Opt; keypad keys by scan code, so Num1 to Num6 work with NumLock off; AltGr and Win never make a chord.
std::optional<KeyChord> chord(const KeyPress &press);
// One Ctrl for the Mac's Cmd and Ctrl: a chord with Ctrl matches either spelling.
std::optional<KeyAction> action(const KeyMap &map, const KeyChord &chord);
// Two keymap.json entries that are one key here, by their names; reported like a broken map.
std::optional<std::pair<QString, QString>> collision(const KeyMap &map);

} // namespace KeyInput
