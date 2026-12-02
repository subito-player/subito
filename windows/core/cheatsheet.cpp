#include "cheatsheet.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace CheatSheet {

enum class Group { show, moving, safety };

struct Entry
{
    Group group;
    int order;
    double value;
    Row row;

    // 5 s back, 5 s forward, then 30 s back, 30 s forward.
    auto rank() const { return std::make_tuple(int(group), order, std::fabs(value), value); }
};

// Two columns per line: Hungarian, then English.
struct Words
{
    Lang lang;

    QString pick(const char *hu, const char *en) const { return QString::fromUtf8(lang == Lang::hu ? hu : en); }

    QString title() const { return pick("Puskalap", "Cheat sheet"); }
    QString note() const
    {
        return pick(
            "A kivetítő csak billentyűre vált. Ami megerősítést kér: nyomd meg újra 3 mp-en belül.",
            "The projector changes only on a key press. Anything that asks to confirm: press again within 3 s.");
    }
    QString armNumber() const
    {
        return pick("Klip előkészítése a száma alapján (ebben a filmben)", "Arm a clip by its number (in this movie)");
    }
    QString slotCovers() const
    {
        return pick("Slot takarás be / ki, a slot száma szerint", "Slot cover on / off, by slot number");
    }
    QString quit() const { return pick("Kilépés: nyomd meg kétszer 3 mp-en belül", "Quit: press twice within 3 s"); }
    QString escape() const { return pick("Nem csinál semmit", "Does nothing"); }

    QString title(Group group) const
    {
        switch (group) {
        case Group::show:
            return pick("Műsor", "Show");
        case Group::moving:
            return pick("Mozgás", "Moving");
        case Group::safety:
            break;
        }
        return pick("Hang és biztonság", "Sound and safety");
    }

    // Hungarian writes a decimal comma.
    QString seconds(double delta) const
    {
        const QString text = QString::asprintf("%g", std::fabs(delta));
        return lang == Lang::hu ? QString(text).replace('.', ',') : text;
    }

    QString label(const KeyAction &action) const
    {
        if (action.kind == KeyAction::Kind::toggleAdvanced)
            return pick("Haladó nézet (tulajdonosnak)", "Advanced view (owner)");
        const Command &command = action.command;
        const QString amount = seconds(command.seconds);
        switch (command.kind) {
        case Command::Kind::go:
            return pick("GO: indul az előkészített elem", "GO: start the armed item");
        case Command::Kind::playPause:
            return pick("Élő klip: lejátszás / megállítás", "Live clip: play / pause");
        case Command::Kind::toggleCover:
            if (command.cover.kind == Cover::Kind::black)
                return pick("Fekete takarás be / ki", "Black cover on / off");
            return lang == Lang::hu
                       ? QString::number(command.cover.number) + QString::fromUtf8(". logó takarás be / ki")
                       : "Logo " + QString::number(command.cover.number) + " cover on / off";
        case Command::Kind::seekLive:
            if (command.seconds < 0)
                return lang == Lang::hu ? QString::fromUtf8("Élő klip: ") + amount + " mp vissza"
                                        : "Live clip: back " + amount + " s";
            return lang == Lang::hu ? QString::fromUtf8("Élő klip: ") + amount + QString::fromUtf8(" mp előre")
                                    : "Live clip: forward " + amount + " s";
        case Command::Kind::restartLive:
            return pick("Élő klip: vissza az elejére", "Live clip: back to the start");
        case Command::Kind::parkArmed:
            if (command.seconds < 0)
                return lang == Lang::hu ? QString::fromUtf8("Következő klip indulópontja: ") + amount + " mp vissza"
                                        : "Next clip start point: back " + amount + " s";
            return lang == Lang::hu
                       ? QString::fromUtf8("Következő klip indulópontja: ") + amount + QString::fromUtf8(" mp előre")
                       : "Next clip start point: forward " + amount + " s";
        case Command::Kind::armPrevious:
            return pick("Előző elem előkészítése", "Arm the previous item");
        case Command::Kind::armNext:
            return pick("Következő elem előkészítése", "Arm the next item");
        case Command::Kind::toggleMute:
            return pick("Hang ki; bekapcsolás: nyomd meg kétszer 3 mp-en belül (csak próbán)",
                        "Sound off; on: press twice within 3 s (rehearsal only)");
        default:
            // keymap.json binds no other command.
            return {};
        }
    }
};

static std::tuple<Group, int, double> place(const KeyAction &action)
{
    if (action.kind == KeyAction::Kind::toggleAdvanced)
        return {Group::safety, 3, 0};
    const Command &command = action.command;
    switch (command.kind) {
    case Command::Kind::go:
        return {Group::show, 0, 0};
    case Command::Kind::playPause:
        return {Group::show, 1, 0};
    case Command::Kind::toggleCover:
        return command.cover.kind == Cover::Kind::black ? std::make_tuple(Group::show, 2, 0.0)
                                                        : std::make_tuple(Group::show, 3, double(command.cover.number));
    case Command::Kind::seekLive:
        return {Group::moving, 0, command.seconds};
    case Command::Kind::restartLive:
        return {Group::moving, 1, 0};
    case Command::Kind::parkArmed:
        return {Group::moving, 2, command.seconds};
    case Command::Kind::armPrevious:
        return {Group::moving, 3, 0};
    case Command::Kind::armNext:
        return {Group::moving, 4, 0};
    case Command::Kind::toggleMute:
        return {Group::safety, 0, 0};
    default:
        return {Group::safety, 4, 0};
    }
}

std::vector<Section> sections(const KeyMap &keyMap, Lang lang, const Label &label)
{
    const Words words{lang};
    std::vector<Entry> entries;
    std::vector<std::pair<qint64, KeyChord>> numbers;
    std::vector<std::pair<qint64, KeyChord>> pictures;
    for (const KeyAction &action : keyMap.actions()) {
        const std::vector<KeyChord> chords = keyMap.chords(action);
        const Command &command = action.command;
        if (action.kind == KeyAction::Kind::command && command.kind == Command::Kind::armNumber) {
            for (const KeyChord &chord : chords)
                numbers.emplace_back(command.number, chord);
            continue;
        }
        if (action.kind == KeyAction::Kind::command && command.kind == Command::Kind::toggleCover &&
            command.cover.kind == Cover::Kind::logo && command.cover.number > logoCount) {
            for (const KeyChord &chord : chords)
                pictures.emplace_back(command.cover.number - logoCount, chord);
            continue;
        }
        const auto [group, order, value] = place(action);
        Row row{words.label(action), {}};
        for (const KeyChord &chord : chords)
            row.keys.append(label(chord, lang));
        entries.push_back({group, order, value, row});
    }
    const auto byNumber = [](const auto &a, const auto &b) { return a.first < b.first; };
    if (!numbers.empty()) {
        std::stable_sort(numbers.begin(), numbers.end(), byNumber);
        Row row{words.armNumber(), {}};
        for (const auto &[number, chord] : numbers) {
            row.keys.append(chord.name() == QString::number(number)
                                ? chord.name()
                                : label(chord, lang) + " (" + QString::number(number) + ')');
        }
        entries.push_back({Group::moving, 5, 0, row});
    }
    // One row for all six, so the sheet stays one page.
    if (!pictures.empty()) {
        std::stable_sort(pictures.begin(), pictures.end(), byNumber);
        Row row{words.slotCovers(), {}};
        for (const auto &[number, chord] : pictures) {
            row.keys.append(chord.name() == "Num" + QString::number(number)
                                ? label(chord, lang)
                                : label(chord, lang) + " (" + QString::number(number) + ')');
        }
        entries.push_back({Group::show, 4, 0, row});
    }
    // The quit key and Esc are fixed in the app; a key map that binds them gets its own row instead.
    const KeyChord quit("Q", Modifier::command);
    if (!keyMap.action(quit))
        entries.push_back({Group::safety, 1, 0, {words.quit(), {label(quit, lang)}}});
    const KeyChord escape("Escape");
    if (!keyMap.action(escape))
        entries.push_back({Group::safety, 2, 0, {words.escape(), {label(escape, lang)}}});
    std::stable_sort(entries.begin(), entries.end(),
                     [](const Entry &a, const Entry &b) { return a.rank() < b.rank(); });
    std::vector<Section> result;
    for (const Group group : {Group::show, Group::moving, Group::safety}) {
        Section section{words.title(group), {}};
        for (const Entry &entry : entries) {
            if (entry.group == group)
                section.rows.push_back(entry.row);
        }
        if (!section.rows.empty())
            result.push_back(section);
    }
    return result;
}

QString escape(const QString &text)
{
    return QString(text)
        .replace('&', QLatin1String("&amp;"))
        .replace('<', QLatin1String("&lt;"))
        .replace('>', QLatin1String("&gt;"))
        .replace('"', QLatin1String("&quot;"));
}

QString html(const KeyMap &keyMap, Lang lang, const Label &label)
{
    const Words words{lang};
    QString body;
    for (const Section &section : sections(keyMap, lang, label)) {
        body += "<h2>" + escape(section.title) + "</h2>\n<table>\n";
        for (const Row &row : section.rows) {
            QStringList keys;
            for (const QString &key : row.keys)
                keys.append("<kbd>" + escape(key) + "</kbd>");
            body += "<tr><td class=\"keys\">" + keys.join(' ') + "</td><td>" + escape(row.label) + "</td></tr>\n";
        }
        body += QLatin1String("</table>\n");
    }
    const QString title = escape(words.title());
    return "<!doctype html>\n<html lang=\"" + QLatin1String(lang == Lang::hu ? "hu" : "en") +
           "\">\n<head>\n<meta charset=\"utf-8\">\n<title>" + title + "</title>\n" + QLatin1String(R"(<style>
@page { size: A4; margin: 12mm; }
html, body { background: #fff; color: #000; }
body { font: 18px/1.25 -apple-system, "Helvetica Neue", Arial, sans-serif; max-width: 186mm; margin: 0 auto; }
h1 { font-size: 30px; margin: 0 0 2mm; }
.note { margin: 0 0 3mm; }
h2 { font-size: 20px; margin: 4mm 0 1mm; border-bottom: 2px solid #000; }
table { width: 100%; border-collapse: collapse; }
td { padding: 1mm 2mm 1mm 0; vertical-align: top; border-bottom: 1px solid #999; }
td.keys { width: 45%; }
kbd { font: 700 16px Menlo, monospace; border: 1.5px solid #000; border-radius: 4px; padding: 0 4px; }
</style>
</head>
<body>
)") + "<h1>" +
           title + "</h1>\n<p class=\"note\">" + escape(words.note()) + "</p>\n" + body + "</body>\n</html>\n";
}

} // namespace CheatSheet
