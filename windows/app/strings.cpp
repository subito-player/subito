#include "strings.h"

#include "editmode.h"
#include "paths.h"

#include <algorithm>
#include <cmath>

namespace {
struct Pair
{
    const char *hungarian;
    const char *english;
};

bool useEnglish = false;

// Same order as Strings::Id.
const Pair table[] = {
    {"SUBITO WINDOWS-TESZT", "SUBITO WINDOWS TEST"},
    {"Enter GO   Fel/Le NEXT   Szóköz lejátszás/szünet   Bal/Jobb 5 mp ugrás (Shift: 30 mp)   Alt+Bal/Jobb "
     "NEXT parkolása   Home elejére   B fekete   L 1. logó   Shift+L 2. logó   Ctrl+Q kétszer: kilépés",
     "Enter GO   Up/Down NEXT   Space play/pause   Left/Right seek 5 s (Shift: 30 s)   Alt+Left/Right park NEXT   "
     "Home restart   B black   L logo 1   Shift+L logo 2   Ctrl+Q twice: quit"},
    {"Tévé:", "TV:"},
    {"Gombok:", "Keys:"},
    {"Takarás:", "Cover:"},
    {"Utolsó gomb:", "Last key:"},
    {"Utolsó GO:", "Last GO:"},
    {"Állapot:", "Status:"},
    {"Grafika:", "Graphics:"},
    {"Napló:", "Log:"},
    {"NINCS, a kimenet rejtve (Win+P: Kiterjesztés)", "MISSING, the output is hidden (Win+P: Extend)"},
    {"rajta van: %1", "covered by %1"},
    {"az appba mennek", "reaching the app"},
    {"NEM AZ APPBA MENNEK: kattints ebbe az ablakba", "NOT REACHING THE APP: click this window"},
    {"nincs", "none"},
    {"FEKETE", "BLACK"},
    {"%1. LOGÓ", "LOGO %1"},
    {"GO elutasítva: nincs NEXT", "GO refused: nothing is NEXT"},
    {"GO elutasítva: a NEXT még nem kész", "GO refused: NEXT has no frame ready yet"},
    {"GO elutasítva: a NEXT nem játszható, lásd a naplót", "GO refused: NEXT cannot play, see the log"},
    {"Megy: %1", "Playing %1"},
    {"Kilépés: nyomd meg újra 3 mp-en belül", "Press again within 3 s to quit"},
    {"A(z) %1. logó üres, vagy nem tölthető be", "Logo %1 is empty or cannot load"},
    {"A mozgó logó nem játszható: %1", "The moving logo cannot play: %1"},
    {"A parkolás nem igazolt (%1), a GO engedélyezve", "Park not confirmed (%1), GO allowed"},
    {"Nincs klip: %1", "No clips in %1"},
    {"Klipek innen: %1", "Clips from %1"},
    {"megy", "playing"},
    {"szünetel", "paused"},
    {"véget ért, az utolsó kocka áll", "ended, last frame held"},
    {"kész", "ready"},
    {"töltődik, a GO vár", "loading, GO waits"},
    {"NEM JÁTSZHATÓ, lásd a naplót", "CANNOT PLAY, see the log"},
    {"A grafika nem indult: %1. A kimenet nem működik.", "Graphics failed: %1. The output stays off."},
    {"a napló nem írható az exe mellé", "cannot write the log next to the exe"},
    {"%1/%2. TESZT: %3", "TEST %1 OF %2: %3"},
    {"Y = igen   N = nem", "Y = yes   N = no"},
    {"Ctrl+Y = igen   Ctrl+N = nem (itt az Y és az N is tesztelendő gomb)",
     "Ctrl+Y = yes   Ctrl+N = no (here Y and N are keys to test)"},
    {"A teszt kész. Utolsó ellenőrzés, a kényszerített leállítás: egy második cmd ablakban itt írd be: taskkill /F "
     "/IM Subito.exe, próbáld az egeret a tévére húzni, aztán indítsd el újra: Subito.exe --drill, és lépj ki "
     "kétszer Ctrl+Q-val. Hozd el a mappából a Subito.log fájlt.",
     "Test done. Last check, the forced stop: in a second cmd window here type taskkill /F /IM Subito.exe, try to "
     "move the mouse onto the TV, then start Subito.exe --drill once more and quit it with Ctrl+Q twice. Bring back "
     "the Subito.log file from this folder."},
    {"Eddigi GO-k: %1 / 30", "GOs so far: %1 of 30"},
    {"Hátralévő idő: %1", "Time left: %1"},
    {"Lenyomott gombok: %1", "Keys pressed: %1"},
    {"Tévé neve:", "TV name:"},
    {"Frissítés:", "Refresh rates:"},
    {"Tápellátás:", "Power:"},
    {"Hangeszköz:", "Sound device:"},
    {"Kimeneti ablak:", "Output window:"},
};
static_assert(sizeof table / sizeof table[0] == Strings::Count, "one pair per Strings::Id");
} // namespace

namespace Strings {
void setEnglish(bool english)
{
    useEnglish = english;
}

bool english()
{
    return useEnglish;
}

QString get(Id id)
{
    return pick(table[id].hungarian, table[id].english);
}

QString logText(Id id)
{
    return QString::fromUtf8(table[id].english);
}

QString pick(const char *hungarian, const char *english)
{
    return QString::fromUtf8(useEnglish ? english : hungarian);
}
} // namespace Strings

QString clockText(double seconds, Rounding rule)
{
    const double rounded = rule == Rounding::up     ? std::ceil(seconds)
                           : rule == Rounding::down ? std::floor(seconds)
                                                    : std::round(seconds);
    const int total = std::isfinite(rounded) ? int(std::clamp(rounded, 0.0, 359999.0)) : 0;
    return QString("%1:%2").arg(total / 60).arg(total % 60, 2, 10, QChar('0'));
}

namespace {
// "+5", "-30": Swift's %+g.
QString signedSeconds(double seconds)
{
    return (seconds >= 0 ? "+" : "") + QString::number(seconds, 'g', 6);
}

// A run of numbers as "1-6", anything else as "2, 5".
QString numbers(const std::vector<qint64> &list)
{
    if (list.size() > 1 && list.back() - list.front() == qint64(list.size()) - 1)
        return QString("%1-%2").arg(list.front()).arg(list.back());
    QStringList parts;
    for (const qint64 number : list)
        parts << QString::number(number);
    return parts.join(", ");
}
} // namespace

QString Texts::pick(const char *hungarian, const char *english) const
{
    return QString::fromUtf8(lang == Lang::hu ? hungarian : english);
}

QString Texts::mirroring() const
{
    return pick("Tükrözés: a projektor a laptop képét mutatja", "Mirroring: the projector shows the laptop screen");
}

QString Texts::emptyConcert() const
{
    return pick("Üres koncert. Húzz ide egy filmet (.movie.json vagy klipmappa), vagy Szerkesztés, majd + Film.",
                "Empty concert. Drag a movie here (.movie.json or a clip folder), or Edit, then + Movie.");
}

QString Texts::emptyMovie() const
{
    return pick("Üres film. Húzz ide klipeket, vagy Szerkesztés, majd + Klip.",
                "Empty movie. Drag clips here, or Edit, then + Clip.");
}

// One Windows dialog cannot pick a file or a folder, so a clip names its folder.
QString Texts::openMessage() const
{
    return pick("Koncert (.concert.json), film (.movie.json), vagy egy klip a klipeket tartalmazó mappából",
                "A concert (.concert.json), a movie (.movie.json), or any clip in a folder of clips");
}

QString Texts::display(const QString &name, quint32 id) const
{
    return name.isEmpty() ? pick("Kijelző %1", "Display %1").arg(id) : name;
}

QString Texts::confirmOutput(const QString &name) const
{
    return pick("Kattints újra: kimenet → %1", "Click again: output → %1").arg(name);
}

QString Texts::outputWindowTitle(const QString &app) const
{
    return pick("%1: kimenet", "%1: output").arg(app);
}

QString Texts::projector(const QString &name, double hz) const
{
    const QString label = pick("Projektor: %1", "Projector: %1").arg(name);
    if (!(hz > 0))
        return label;
    return label + " · " + QString::number(hz, 'f', hz == std::round(hz) ? 0 : 2) + " Hz";
}

QString Texts::audioOn(const QString &device) const
{
    const QString label = pick("HANG BE", "AUDIO ON");
    return device.isEmpty() ? label : label + " → " + device;
}

QString Texts::focusLost() const
{
    return pick("A BILLENTYŰK NEM AZ APPHOZ MENNEK. KATTINTS IDE.", "KEYS ARE NOT REACHING THE APP. CLICK HERE.");
}

QString Texts::filePicker() const
{
    return pick("Fájlválasztó nyitva: a billentyűk a panelbe mennek", "File picker open: keys go to the picker");
}

QString Texts::noProjectorBanner() const
{
    return pick("NINCS PROJEKTOR. ELLENŐRIZD A KÁBELT. A LEJÁTSZÁS NEM ÁLL LE.",
                "NO PROJECTOR. CHECK THE CABLE. PLAYBACK KEEPS RUNNING.");
}

QString Texts::notice(const Notice &notice) const
{
    switch (notice.kind) {
    case Notice::Kind::nothingArmed:
        return pick("Nincs semmi előkészítve", "Nothing armed");
    case Notice::Kind::armedNotReady:
        return pick("A következő klip még töltődik", "Next clip is still loading");
    case Notice::Kind::soundLockedInConcert:
        return pick("Koncert módban a hang mindig ki van kapcsolva", "Sound is always off in concert mode");
    case Notice::Kind::confirmUnmute:
        return pick("A hang bekapcsolásához nyomd meg újra: %1 (3 mp)", "Press %1 again to turn sound on (3 s)")
            .arg(key(KeyAction::of({Command::Kind::toggleMute})));
    case Notice::Kind::confirmMode:
        return pick("Kattints újra: váltás %1 módra (3 mp)", "Click again to switch to %1 (3 s)")
            .arg(name(notice.mode));
    case Notice::Kind::confirmUnlock:
        return pick("Kattints újra a szerkesztés feloldásához (3 mp)", "Click again to unlock editing (3 s)");
    case Notice::Kind::confirmQuit:
        return pick("Nyomd meg újra a Ctrl+Q-t a kilépéshez (3 mp)", "Press Ctrl+Q again to quit (3 s)");
    case Notice::Kind::confirmQuitClick:
        return pick("Koncert: a kilépéshez kattints ide (5 mp)", "Concert: click here to quit (5 s)");
    case Notice::Kind::pictureEmpty:
        return pick("%1 üres", "%1 is empty").arg(picture(int(notice.picture)));
    case Notice::Kind::pictureCannotLoad:
        break;
    }
    return pick("%1 nem tölthető be: %2", "%1 cannot be loaded: %2").arg(picture(int(notice.picture)), notice.file);
}

QString Texts::key(const KeyAction &action) const
{
    const std::vector<KeyChord> chords = keyMap->chords(action);
    return chords.empty() ? QStringLiteral("-") : key(chords.front());
}

QString Texts::shutdownReason(const QString &app) const
{
    return pick("A(z) %1 fut: előbb lépj ki belőle (Ctrl+Q kétszer)",
                "%1 is running a show: quit it first (Ctrl+Q twice)")
        .arg(app);
}

QString Texts::picture(int number) const
{
    const QString name =
        number >= 1 && number <= int(pictures.size()) && pictures[number - 1] ? pictures[number - 1]->name : QString();
    return name.isEmpty() ? pictureTitle(number) : name;
}

QString Texts::logoCue(qint64 number) const
{
    return number >= 1 && number <= logoCount ? picture(int(number)) : logo() + ' ' + QString::number(number);
}

QString Texts::cover(const Cover &cover) const
{
    return cover.kind == Cover::Kind::black ? black() : picture(int(cover.number));
}

QString Texts::number(const Cue &cue) const
{
    const std::optional<qint64> number = cue.kind == Cue::Kind::clip ? cue.clip.resolvedNumber() : std::nullopt;
    return number ? QString("%1").arg(*number, 2, 10, QChar('0')) : QString();
}

QString Texts::label(const Cue &cue) const
{
    switch (cue.kind) {
    case Cue::Kind::clip:
        return cue.clip.resolvedTitle();
    case Cue::Kind::black:
        return black();
    case Cue::Kind::breakScreen:
        return QString("%1 %2 %3")
            .arg(cue.item.text.value_or(breakTitle()), QString::number(cue.item.minutes, 'g', 6), minutes());
    case Cue::Kind::logo:
        break;
    }
    return logoCue(cue.logo);
}

QString Texts::title(const Cue &cue) const
{
    const QString prefix = number(cue);
    return prefix.isEmpty() ? label(cue) : prefix + ' ' + label(cue);
}

QString Texts::pictureTitle(int number) const
{
    return number > logoCount ? Pictures::slotName(std::nullopt, number) : logo() + ' ' + QString::number(number);
}

QString Texts::newMovieMessage() const
{
    return pick("Klipeket tartalmazó mappa, vagy hozz létre egy új, üres mappát",
                "A folder of clips, or create a new empty folder");
}

QString Texts::confirmDelete(const QString &name) const
{
    return pick("Kattints újra a törléshez: %1 (3 mp)", "Click again to delete %1 (3 s)").arg(name);
}

// One Windows dialog cannot pick a file or a folder, so a clip names its folder.
QString Texts::addMovieMessage() const
{
    return pick("Film (.movie.json), vagy egy klip a klipeket tartalmazó mappából",
                "A movie (.movie.json), or any clip in a folder of clips");
}

QString Texts::pictureFileMessage(int number) const
{
    return pick("%1: kép, vagy hang nélkül ismétlődő videó (MP4, MOV, M4V)",
                "%1: an image, or a video that loops silently (MP4, MOV, M4V)")
        .arg(pictureTitle(number));
}

QString Texts::confirmEmpty(const QString &name) const
{
    return pick("Kattints újra a kiürítéshez: %1 (3 mp)", "Click again to empty %1 (3 s)").arg(name);
}

QString Texts::editNotice(const EditNotice &notice) const
{
    switch (notice.kind) {
    case EditNotice::Kind::refused:
        switch (notice.refusal) {
        case EditRefusal::liveItemLocked:
            return pick("Az élő elem nem mozgatható és nem törölhető", "The live item cannot be moved or deleted");
        case EditRefusal::movieInMovie:
            return pick("Filmbe nem tehető film", "A movie cannot go inside a movie");
        case EditRefusal::clipInConcert:
            return pick("Klip csak filmbe kerülhet", "Clips go inside a movie");
        case EditRefusal::noSuchItem:
            break;
        }
        return pick("Ez az elem már nincs meg", "That item is gone");
    case EditNotice::Kind::selectMovie:
        return pick("Jelölj ki egy sort abban a filmben, ahova a klip kerüljön",
                    "Select a row in the movie the clip goes into");
    case EditNotice::Kind::emptyTitle:
        return pick("A cím nem lehet üres", "The title cannot be empty");
    case EditNotice::Kind::invalidTime:
        return pick("Érvénytelen idő, így írd: 3:25", "Invalid time, type it like 3:25");
    case EditNotice::Kind::invalidMinutes:
        return pick("Érvénytelen percszám", "Invalid number of minutes");
    case EditNotice::Kind::cannotAddMovie:
        if (notice.error)
            return pick("A film nem adható hozzá: %1", "Cannot add the movie: %1").arg(showError(*notice.error));
        return pick("A film nem adható hozzá: %1 nem olvasható", "Cannot add the movie: %1 cannot be read")
            .arg(notice.file);
    case EditNotice::Kind::concertAsMovie:
        return pick("Koncert nem tehető filmként egy koncertbe", "A concert can't be added as a movie");
    case EditNotice::Kind::clickSelects:
        break;
    }
    return pick("Szerkesztés: a kattintás kijelöl, a vetítéshez lépj ki a Szerkesztésből",
                "Edit mode: a click selects. Leave Edit to show it on the projector.");
}

QString Texts::cannotPlay(const QString &cue, const QString &reason) const
{
    return pick("%1 nem játszható le: %2", "%1 cannot play: %2").arg(cue, reason);
}

QString Texts::pictureUnconfirmed(const QString &cue) const
{
    return pick("%1: a kép nincs megerősítve, a GO működik", "%1: picture not confirmed, GO still works").arg(cue);
}

QString Texts::problem(const Problem &problem) const
{
    const QString brokenMap = pick("A billentyűkiosztás hibás, az alap billentyűk működnek: %1",
                                   "The key map is broken, the default keys work: %1");
    switch (problem.kind) {
    case Problem::Kind::show:
        if (problem.showError)
            return pick("A műsor nem nyitható meg: %1", "Cannot open the show: %1").arg(showError(*problem.showError));
        return pick("A műsor nem nyitható meg: %1 nem olvasható", "Cannot open the show: %1 cannot be read")
            .arg(problem.file);
    case Problem::Kind::keyMap:
        return brokenMap.arg(problem.keyMapError ? keyMapError(*problem.keyMapError) : QString());
    case Problem::Kind::keyCollision:
        return brokenMap.arg(
            pick("a(z) %1 és a(z) %2 Windowson ugyanaz a billentyű", "%1 and %2 are the same key on Windows")
                .arg(problem.first, problem.second));
    case Problem::Kind::defaultSet:
        return pick("Az alapkészlet (logók és slotok) üres: %1", "The default set (logos and slots) is empty: %1")
            .arg(problem.showError ? showError(*problem.showError) : QString());
    case Problem::Kind::save:
        return pick("Nem sikerült menteni: %1: %2", "Cannot save %1: %2").arg(problem.file, problem.first);
    case Problem::Kind::defaultSetUnreadable:
        return pick("A slots.json nem olvasható (más program használja, vagy nincs jogosultság), a kép nincs mentve",
                    "slots.json cannot be read (in use, or no permission), the picture was not saved");
    case Problem::Kind::defaultSetMoved:
        return pick("A hibás slots.json félretéve: %1", "The broken slots.json was set aside as %1").arg(problem.file);
    case Problem::Kind::graphics:
        break;
    }
    return pick("A grafika nem indult: %1. A kimenet nem működik.", "Graphics failed: %1. The output stays off.")
        .arg(problem.first);
}

QString Texts::slotsWithoutKeys(const std::vector<qint64> &missing) const
{
    return pick("Ezeknek a slotoknak nincs billentyűje a keymap.json-ban: %1",
                missing.size() == 1 ? "Slot %1 has no key in keymap.json" : "Slots %1 have no keys in keymap.json")
        .arg(numbers(missing));
}

QString Texts::showError(const ShowError &error) const
{
    const QString name = paths::fileName(error.file);
    switch (error.kind) {
    case ShowError::Kind::fileMissing:
        return pick("%1 hiányzik vagy nem olvasható", "%1 is missing or unreadable").arg(name);
    case ShowError::Kind::invalidJSON:
        return pick("%1 hibás, nem olvasható be", "%1 is not valid").arg(name);
    case ShowError::Kind::unsupportedFormat:
        return pick("%1 %2. formátumú, ez a verzió csak a(z) %3. formátumot olvassa",
                    "%1 uses format %2, this version reads format %3")
            .arg(name)
            .arg(error.format)
            .arg(currentFormat);
    case ShowError::Kind::movieContainsMovie:
        return pick("%1 film, de egy másik filmet tartalmaz", "%1 is a movie but contains another movie").arg(name);
    case ShowError::Kind::concertHasClip:
        return pick("%1 koncert, de klip van benne; a klipek filmbe kerülnek",
                    "%1 is a concert but contains a clip; clips go inside a movie")
            .arg(name);
    case ShowError::Kind::movieFileMissing:
        break;
    }
    return pick("%1 a(z) %2 filmre hivatkozik, ami nem létezik", "%1 refers to %2, which does not exist")
        .arg(name, error.path);
}

QString Texts::keyMapError(const KeyMapError &error) const
{
    switch (error.kind) {
    case KeyMapError::Kind::invalidJSON:
        return pick("a keymap.json nem olvasható be", "keymap.json is not valid");
    case KeyMapError::Kind::unreadable:
        return pick("a keymap.json nem nyitható meg", "keymap.json cannot be read");
    case KeyMapError::Kind::unsupportedFormat:
        return pick("a keymap.json %1. formátumú, ez a verzió csak a(z) %2. formátumot olvassa",
                    "keymap.json uses format %1, this version reads format %2")
            .arg(error.format)
            .arg(KeyMap::format);
    case KeyMapError::Kind::unknownChord:
        return pick("ismeretlen billentyű: %1", "unknown key %1").arg(error.text);
    case KeyMapError::Kind::unknownAction:
        return pick("%1: ismeretlen művelet: %2", "%1 has an unknown action %2").arg(error.text, error.detail);
    case KeyMapError::Kind::shiftedKey:
        return pick("%1 csak Shifttel írható, ezt írd helyette: %2", "%1 needs Shift, write %2 instead")
            .arg(error.text, error.detail);
    case KeyMapError::Kind::noGo:
        break;
    }
    return pick("nincs benne GO billentyű", "it has no key for GO");
}

QString Texts::loadFailure(LoadFailure failure) const
{
    switch (failure) {
    case LoadFailure::CannotLoad:
        return pick("a fájl nem tölthető be", "the file cannot be loaded");
    case LoadFailure::PlaybackFailed:
        return pick("a lejátszás megszakadt", "playback failed");
    case LoadFailure::PictureUnconfirmed:
        break;
    }
    return pick("a kép nincs megerősítve", "picture not confirmed");
}

QString Texts::action(const KeyResult &result) const
{
    if (result.kind == KeyResult::Kind::nothing)
        return nothing();
    if (result.kind == KeyResult::Kind::advanced)
        return pick("Haladó nézet", "Advanced view");
    if (result.kind == KeyResult::Kind::stressStopped)
        return pick("Stresszteszt leállítva", "Stress test stopped");
    const Command &command = result.command;
    switch (command.kind) {
    case Command::Kind::go:
        return go();
    case Command::Kind::playPause:
        return pick("Lejátszás/megállítás", "Play/pause");
    case Command::Kind::toggleCover:
        return cover(command.cover);
    case Command::Kind::seekLive:
        return pick("Ugrás %1 mp", "Seek %1 s").arg(signedSeconds(command.seconds));
    case Command::Kind::restartLive:
        return restart();
    case Command::Kind::parkArmed:
        return pick("Következő %1 mp", "Next %1 s").arg(signedSeconds(command.seconds));
    case Command::Kind::parkArmedAt:
        return pick("Következő @ %1", "Next @ %1").arg(clockText(command.seconds));
    case Command::Kind::armNext:
        return pick("Előkészítés: következő", "Arm next");
    case Command::Kind::armPrevious:
        return pick("Előkészítés: előző", "Arm previous");
    case Command::Kind::armNumber:
        return pick("Előkészítés: %1. klip", "Arm clip %1").arg(command.number);
    case Command::Kind::arm:
        return pick("Előkészítés", "Arm");
    case Command::Kind::toggleMute:
        return sound();
    case Command::Kind::requestMode:
        return pick("Módváltás", "Mode switch");
    case Command::Kind::unlockEditing:
        return pick("Szerkesztés feloldása", "Unlock editing");
    case Command::Kind::lockEditing:
        return pick("Zárolás", "Lock");
    case Command::Kind::requestQuit:
    case Command::Kind::confirmQuitByClick:
        return pick("Kilépés", "Quit");
    case Command::Kind::armedReady:
    case Command::Kind::liveEnded:
        break;
    }
    return {};
}

// --- Preflight, recovery, logs and the output view (W4) ---

QString Texts::everyClipPlays(int count) const
{
    return pick("Minden klip lejátszható (%1)", "Every clip plays (%1)").arg(count);
}

QString Texts::manual(ManualCheck check) const
{
    switch (check) {
    case ManualCheck::doNotDisturb:
        return pick("Ne zavarjanak bekapcsolva", "Do not disturb on");
    case ManualCheck::updates:
        return pick("Windows Update szüneteltetve", "Windows Update paused");
    case ManualCheck::background:
        return pick("Fekete háttér minden kijelzőn", "Black background on every display");
    case ManualCheck::backup:
        break;
    }
    return pick("Tartalék gép kész", "Backup rig ready");
}

QString Texts::finding(const Finding &finding) const
{
    const bool ok = finding.severity == Severity::ok;
    switch (finding.kind) {
    case Finding::Kind::fileMissing:
        return pick("A fájl hiányzik", "File is missing");
    case Finding::Kind::notPlayable:
        return pick("Nem játszható le", "Cannot be played");
    case Finding::Kind::noVideo:
        return pick("Nincs benne kép", "Has no picture");
    case Finding::Kind::size:
        return pick("Nem 1920x1080, de lejátszható", "Not 1920x1080, still plays");
    case Finding::Kind::frameRate:
        return pick("Nem 23,976 fps, de lejátszható", "Not 23.976 fps, still plays");
    case Finding::Kind::length:
        return pick("A hossza eltér a tervezett vég + ráhagyás összegétől", "Length differs from planned end + tail");
    case Finding::Kind::plannedEnd:
        return pick("A tervezett vég a klip vége után van", "Planned end is after the clip ends");
    case Finding::Kind::logo:
        return pick("A logó nem tölthető be: a gombja nem csinál semmit, logó elemként fekete lesz",
                    "Logo cannot be loaded: its key does nothing, a logo cue shows black");
    case Finding::Kind::slot:
        return pick("A slot nem tölthető be, a gombja nem csinál semmit",
                    "Slot cannot be loaded, its key does nothing");
    case Finding::Kind::logoNumber:
        return pick("Nincs ilyen sorszámú logó a műsorban, helyette fekete lesz",
                    "The show has no logo with this number, shows black instead");
    case Finding::Kind::emptyShow:
        return pick("A műsor üres", "The show has no cues");
    case Finding::Kind::defaultSet:
        return pick("Az alapkészlet (slots.json) hibás", "The default set (slots.json) is broken");
    case Finding::Kind::projector:
        return ok ? pick("Projektor csatlakoztatva", "Projector connected") : pick("Nincs projektor", "No projector");
    case Finding::Kind::mirrored:
        return mirroring();
    case Finding::Kind::refreshRate:
        return pick("Frissítési gyakoriság", "Refresh rate");
    case Finding::Kind::betterRefreshRate:
        return pick("Jobb frissítési gyakoriság is van: Gépház > Rendszer > Kijelző > Speciális kijelző",
                    "A better refresh rate is available: Settings > System > Display > Advanced display");
    case Finding::Kind::power:
        return ok ? pick("Töltő csatlakoztatva", "Power adapter connected")
                  : pick("Akkumulátorról megy, dugd be a töltőt", "Running on battery, plug in the power adapter");
    case Finding::Kind::spaces:
        return ok ? pick("A kijelzők külön Spaces-ben vannak", "Displays have separate Spaces")
                  : pick("A kijelzők nincsenek külön Spaces-ben", "Displays do not have separate Spaces");
    case Finding::Kind::sound:
        return ok ? pick("Hangkimenet", "Sound output")
                  : pick("A hang egy kijelzőre megy (HDMI/DisplayPort)", "Sound goes to a display (HDMI/DisplayPort)");
    case Finding::Kind::notChecked:
        return pick("Nem ellenőrizhető: 10 mp alatt nem nyílt meg, a következő ellenőrzéskor újra próbálja",
                    "Not checked: it did not open within 10 s, tried again at the next check");
    case Finding::Kind::windowsOnly:
        break;
    }
    return pick("Itt lejátszható, a Mac appban nem", "Plays here, not on the Mac app");
}

QString Texts::clipsCannotPlay(int count) const
{
    return pick("%1 klip nem játszható", count == 1 ? "1 clip cannot play" : "%1 clips cannot play").arg(count);
}

QString Texts::warnings(int count) const
{
    return pick("%1 figyelmeztetés", count == 1 ? "1 warning" : "%1 warnings").arg(count);
}

QString Texts::recoverySkipped() const
{
    return pick("Helyreállítás kihagyva ismételt összeomlás után", "Recovery skipped after repeated crashes");
}

QString Texts::recovered(const std::optional<Cue> &cue, double position) const
{
    if (!cue)
        return pick("Helyreállítva.", "Recovered.");
    if (cue->kind != Cue::Kind::clip)
        return pick("Helyreállítva. Élő volt: %1.", "Recovered. Was live: %1.").arg(title(*cue));
    const QString name = number(*cue).isEmpty() ? label(*cue) : number(*cue);
    const QString time = clockText(position);
    if (lang == Lang::en)
        return QString("Recovered. Was playing %1 at %2.").arg(name, time);
    // "Az" before a vowel or 5 (öt); -nál after a back-vowel seconds word (három, hat, nyolc, nulla, húsz, harminc).
    const QChar first = name.isEmpty() ? QChar('x') : name.front().toLower();
    const QString article = QString::fromUtf8("aáeéiíoóöőuúüű5").contains(first) ? "Az" : "A";
    const int seconds = std::isfinite(position) ? int(std::clamp(position, 0.0, 359999.0)) % 60 : 0;
    const bool back = seconds % 10 == 3 || seconds % 10 == 6 || seconds % 10 == 8 ||
                      (seconds % 10 == 0 && (seconds / 10 == 0 || seconds / 10 == 2 || seconds / 10 == 3));
    return QString::fromUtf8("Helyreállítva. %1 %2 ment %3-%4.").arg(article, name, time, back ? "nál" : "nél");
}

QString Texts::logsCopied(const QString &folder) const
{
    return pick("Naplók az Asztalon: %1", "Logs copied to the Desktop: %1").arg(folder);
}

QString Texts::logsNotCopied() const
{
    return pick("A naplók nem másolhatók az Asztalra", "Cannot copy the logs to the Desktop");
}

QString Texts::logNotWritten(const QString &file) const
{
    return pick("A napló nem írható: %1", "The log cannot be written: %1").arg(file);
}

QString Texts::presentation(OutputPresentation presentation) const
{
    switch (presentation) {
    case OutputPresentation::fullscreen:
        return pick("Teljes képernyő", "Fullscreen");
    case OutputPresentation::window:
        return pick("Ablakban", "Window");
    case OutputPresentation::off:
        break;
    }
    return pick("Kikapcsolva", "Off");
}

QString Texts::confirmPresentation(OutputPresentation presentation) const
{
    return pick("Kattints újra: nézet → %1", "Click again: view → %1").arg(this->presentation(presentation));
}

QString Texts::presentationNotice(OutputPresentation presentation) const
{
    switch (presentation) {
    case OutputPresentation::fullscreen:
        return {};
    case OutputPresentation::window:
        return pick("Próba: a kimenet ablakban van, nem teljes képernyőn",
                    "Rehearsal: output in a window, not fullscreen");
    case OutputPresentation::off:
        break;
    }
    return pick("Próba: a kimenet kikapcsolva, a projektor nem kap képet",
                "Rehearsal: output off, the projector gets no picture");
}

// --- The key list, the Advanced view, updates and the Claude command (W6) ---

QString Texts::updateBadge(const AppVersion &version) const
{
    return pick("Frissítés: v%1", "Update: v%1").arg(version.description());
}

QString Texts::memory(const QString &now, const QString &launch) const
{
    return pick("%1 · induláskor %2", "%1 · at launch %2").arg(now, launch);
}

QString Texts::goTimings(int count) const
{
    return pick("GO váltási idő billentyűtől (utolsó %1)", "GO switch time from key (last %1)").arg(count);
}

QString Texts::timings(const TimingStats &stats) const
{
    return pick("min %1 · átlag %2 · max %3 ms (%4)", "min %1 · avg %2 · max %3 ms (%4)")
        .arg(stats.min, 0, 'f', 1)
        .arg(stats.average, 0, 'f', 1)
        .arg(stats.max, 0, 'f', 1)
        .arg(stats.count);
}

QString Texts::stressRehearsalOnly() const
{
    return pick("Stresszteszt csak próba módban indítható", "The stress test runs in rehearsal mode only");
}

QString Texts::upToDate(const std::optional<AppVersion> &version) const
{
    const QString shown = version ? " (v" + version->description() + ')' : QString();
    return pick("Naprakész", "Up to date") + shown;
}

QString Texts::updateAvailable(const AppVersion &version) const
{
    return pick("Elérhető frissítés: v%1", "Update available: v%1").arg(version.description());
}

QString Texts::updateFailed(const Update::Failure &failure) const
{
    QString reason;
    switch (failure.kind) {
    case Update::Failure::Kind::notConfigured:
        reason = pick("ez a build nem tud frissítést keresni", "this build cannot check");
        break;
    case Update::Failure::Kind::network:
        reason = pick("nincs kapcsolat", "no connection");
        break;
    case Update::Failure::Kind::http:
        reason = pick("a GitHub %1 hibát adott", "GitHub answered %1").arg(failure.status);
        break;
    case Update::Failure::Kind::malformed:
        reason = pick("érthetetlen válasz", "unreadable answer");
        break;
    case Update::Failure::Kind::noRelease:
        reason = pick("nincs használható kiadás", "no usable release");
        break;
    }
    return pick("Nem sikerült a keresés: %1", "Could not check: %1").arg(reason);
}

QString Texts::claudeCodeCommand() const
{
    return pick("Claude Code: PowerShell-parancs, illeszd be a PowerShellbe",
                "Claude Code: a PowerShell command, paste it into PowerShell");
}

QString Texts::extractFirst() const
{
    return pick("Előbb csomagold ki a zipet egy saját mappába, és onnan indítsd",
                "Extract the zip to a folder of its own first, and start the app from there");
}

QString Texts::logTail(int count) const
{
    return pick("Napló (utolsó %1 sor)", "Log (last %1 lines)").arg(count);
}
