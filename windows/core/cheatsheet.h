#pragma once

#include "keymap.h"
#include "lang.h"

#include <QString>
#include <QStringList>
#include <functional>
#include <vector>

// One printable A4 page per language, built from the loaded key map so a remapped key prints as it works.
namespace CheatSheet {

struct Row
{
    QString label;
    QStringList keys;

    bool operator==(const Row &other) const { return label == other.label && keys == other.keys; }
};

struct Section
{
    QString title;
    std::vector<Row> rows;
};

// A chord as people read it, in the platform's key names (Ctrl and Alt on Windows, Cmd and Opt on the Mac).
using Label = std::function<QString(const KeyChord &, Lang)>;

QString html(const KeyMap &keyMap, Lang lang, const Label &label);
// The same rows feed the printable page and the in-app key list.
std::vector<Section> sections(const KeyMap &keyMap, Lang lang, const Label &label);
QString escape(const QString &text);

} // namespace CheatSheet
