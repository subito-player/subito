#include "keyinput.h"

#include "platform/platform.h"

#include <QHash>
#include <QKeyEvent>
#include <algorithm>
#include <vector>

namespace {
// The numpad sends these with NumLock on or off; the arrows and Home that share them are extended.
const QHash<quint32, QString> keypadScanCodes = {
    {0x52, "Num0"},       {0x4F, "Num1"},        {0x50, "Num2"},         {0x51, "Num3"}, {0x4B, "Num4"},
    {0x4C, "Num5"},       {0x4D, "Num6"},        {0x47, "Num7"},         {0x48, "Num8"}, {0x49, "Num9"},
    {0x4E, "KeypadPlus"}, {0x4A, "KeypadMinus"}, {0x11C, "KeypadEnter"},
};

const QHash<int, QString> namedKeys = {
    {Qt::Key_Return, "Enter"},
    {Qt::Key_Enter, "KeypadEnter"},
    {Qt::Key_Space, "Space"},
    {Qt::Key_Left, "Left"},
    {Qt::Key_Right, "Right"},
    {Qt::Key_Up, "Up"},
    {Qt::Key_Down, "Down"},
    {Qt::Key_Home, "Home"},
    {Qt::Key_End, "End"},
    {Qt::Key_PageUp, "PageUp"},
    {Qt::Key_PageDown, "PageDown"},
    {Qt::Key_Escape, "Escape"},
    {Qt::Key_Tab, "Tab"},
    {Qt::Key_Backtab, "Tab"},
    {Qt::Key_Backspace, "Delete"},
    {Qt::Key_F1, "F1"},
    {Qt::Key_F2, "F2"},
    {Qt::Key_F3, "F3"},
    {Qt::Key_F4, "F4"},
    {Qt::Key_F5, "F5"},
    {Qt::Key_F6, "F6"},
    {Qt::Key_F7, "F7"},
    {Qt::Key_F8, "F8"},
    {Qt::Key_F9, "F9"},
    {Qt::Key_F10, "F10"},
    {Qt::Key_F11, "F11"},
    {Qt::Key_F12, "F12"},
};

bool printable(const QString &text)
{
    return text.size() == 1 && text.at(0) > QChar(' ') && text.at(0) != QChar(0x7f);
}

std::optional<QString> keyName(const KeyPress &press)
{
    if (const auto found = keypadScanCodes.find(press.scanCode); found != keypadScanCodes.end())
        return *found;
    // Without Windows scan codes (the native test build), Qt's keypad flag tells the keypad digits.
    if (press.scanCode == 0 && press.modifiers & Qt::KeypadModifier) {
        if (press.key >= Qt::Key_0 && press.key <= Qt::Key_9)
            return "Num" + QString::number(press.key - Qt::Key_0);
        if (press.key == Qt::Key_Plus)
            return QStringLiteral("KeypadPlus");
        if (press.key == Qt::Key_Minus)
            return QStringLiteral("KeypadMinus");
    }
    if (const auto found = namedKeys.find(press.key); found != namedKeys.end())
        return *found;
    if (printable(press.character))
        return press.character;
    if (press.key > ' ' && press.key < 0x7f)
        return QString(QChar(press.key));
    return std::nullopt;
}

unsigned windowsModifiers(unsigned modifiers)
{
    return modifiers & Modifier::command ? (modifiers & ~unsigned(Modifier::command)) | Modifier::control : modifiers;
}
} // namespace

KeyPress KeyPress::from(const QKeyEvent &event)
{
    KeyPress press;
    press.key = event.key();
    press.modifiers = event.modifiers();
#ifdef Q_OS_WIN
    press.scanCode = event.nativeScanCode();
#endif
    press.character = Platform::keyCharacter(event.nativeVirtualKey());
    press.altGr = Platform::altGr();
    press.repeat = event.isAutoRepeat();
    return press;
}

namespace KeyInput {

std::optional<KeyChord> chord(const KeyPress &press)
{
    // A held Windows key is a shell shortcut, never the plain key reaching the projector.
    if (press.altGr || press.modifiers & Qt::MetaModifier)
        return std::nullopt;
    const std::optional<QString> name = keyName(press);
    if (!name)
        return std::nullopt;
    unsigned modifiers = 0;
    if (press.modifiers & Qt::ShiftModifier)
        modifiers |= Modifier::shift;
    if (press.modifiers & Qt::AltModifier)
        modifiers |= Modifier::option;
    if (press.modifiers & Qt::ControlModifier)
        modifiers |= Modifier::control;
    return KeyChord(*name, modifiers);
}

std::optional<KeyAction> action(const KeyMap &map, const KeyChord &chord)
{
    if (const auto found = map.action(chord))
        return found;
    if (!(chord.modifiers & Modifier::control))
        return std::nullopt;
    return map.action(KeyChord(chord.key, (chord.modifiers & ~unsigned(Modifier::control)) | Modifier::command));
}

std::optional<std::pair<QString, QString>> collision(const KeyMap &map)
{
    std::vector<KeyChord> chords;
    for (const KeyAction &bound : map.actions()) {
        for (const KeyChord &chord : map.chords(bound))
            chords.push_back(chord);
    }
    for (size_t i = 0; i < chords.size(); ++i) {
        for (size_t j = i + 1; j < chords.size(); ++j) {
            const KeyChord &a = chords[i];
            const KeyChord &b = chords[j];
            if (!(KeyChord(a.key, windowsModifiers(a.modifiers)) == KeyChord(b.key, windowsModifiers(b.modifiers))))
                continue;
            QString first = a.name();
            QString second = b.name();
            if (second < first)
                std::swap(first, second);
            return std::make_pair(first, second);
        }
    }
    return std::nullopt;
}

} // namespace KeyInput
