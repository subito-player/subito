#pragma once

#include "engine/player.h"
#include "keymap.h"
#include "lang.h"
#include "outputpresentation.h"
#include "preflight.h"
#include "showloader.h"
#include "slots.h"
#include "stress.h"
#include "update.h"

#include <QString>
#include <optional>
#include <vector>

struct EditNotice;

// m:ss, clamped so a NaN or a huge value never overflows.
enum class Rounding { down, up, nearest };
QString clockText(double seconds, Rounding rule = Rounding::down);

// Only file names and numbers ride along, so Texts can say it in the operator's language.
struct Problem
{
    enum class Kind {
        // showError nullopt: the file system refused, not the show format.
        show,
        keyMap,
        // Two keymap.json entries are one key once Cmd reads as Ctrl.
        keyCollision,
        // slots.json is broken; it stays on disk untouched.
        defaultSet,
        graphics,
        // The editor could not write a show or slots.json: the file's name, the reason in `first`.
        save,
        // slots.json exists but cannot be opened (in use, no permission), so a picture change was refused.
        defaultSetUnreadable,
        // A broken slots.json was moved aside before a change: the new name in `file`.
        defaultSetMoved,
    };
    Kind kind = Kind::show;
    QString file;
    std::optional<ShowError> showError;
    std::optional<KeyMapError> keyMapError;
    // keyCollision: the two chords as written; graphics: the reason.
    QString first;
    QString second;

    bool operator==(const Problem &other) const
    {
        return kind == other.kind && file == other.file && showError == other.showError && first == other.first &&
               second == other.second &&
               (keyMapError ? other.keyMapError && keyMapError->description() == other.keyMapError->description()
                            : !other.keyMapError);
    }
};

struct KeyResult
{
    enum class Kind { command, advanced, stressStopped, nothing };
    Kind kind = Kind::nothing;
    Command command;

    bool operator==(const KeyResult &other) const { return kind == other.kind && command == other.command; }
};

// The operator's text in both languages, as Strings.swift; keys are named from the active map, pictures by name.
struct Texts
{
    Lang lang = Lang::hu;
    const KeyMap *keyMap = &KeyMap::standard();
    std::vector<std::optional<Picture>> pictures;

    QString pick(const char *hungarian, const char *english) const;

    // Top bar
    QString rehearsal() const { return pick("Próba", "Rehearsal"); }
    QString concert() const { return pick("Koncert", "Concert"); }
    QString noShow() const { return pick("Nincs betöltött műsor", "No show loaded"); }
    QString emptyConcert() const;
    QString emptyMovie() const;
    QString noProjector() const { return pick("NINCS PROJEKTOR", "NO PROJECTOR"); }
    QString mirroring() const;
    QString muted() const { return pick("NÉMÍTVA", "MUTED"); }
    QString lastKey() const { return pick("Utolsó gomb", "Last key"); }
    QString output() const { return pick("Kimenet", "Output"); }
    QString automatic() const { return pick("Automatikus", "Automatic"); }
    QString noExternalDisplay() const { return pick("Nincs külső kijelző", "No external display"); }
    QString open() const { return pick("Megnyitás", "Open"); }
    QString openMessage() const;
    QString display(const QString &name, quint32 id) const;
    QString confirmOutput(const QString &name) const;
    QString outputWindowTitle(const QString &app) const;
    QString projector(const QString &name, double hz) const;
    QString audioOn(const QString &device) const;

    // Banners and notices
    QString focusLost() const;
    QString filePicker() const;
    QString concertBanner() const { return pick("KONCERT", "CONCERT"); }
    QString noProjectorBanner() const;
    QString notice(const Notice &notice) const;
    QString quitTarget() const { return pick("KILÉPÉS", "QUIT"); }
    QString key(const KeyChord &chord) const { return chord.label(lang); }
    // The first chord of the action, "-" when none.
    QString key(const KeyAction &action) const;
    QString name(Mode mode) const { return mode == Mode::concert ? concert() : rehearsal(); }
    // Windows shows it while logout or shutdown waits for the app.
    QString shutdownReason(const QString &app) const;

    // Previews and progress
    QString live() const { return pick("ÉLŐ", "LIVE"); }
    QString next() const { return pick("KÖVETKEZŐ", "NEXT"); }
    QString nothing() const { return pick("semmi", "nothing"); }
    QString covered() const { return pick("TAKARVA", "COVERED"); }
    QString running() const { return pick("fut", "running"); }
    QString paused() const { return pick("áll", "paused"); }
    QString loading() const { return pick("töltődik", "loading"); }
    QString toPlannedEnd() const { return pick("tervezett végéig", "to planned end"); }
    QString toClipEnd() const { return pick("klip végéig", "to clip end"); }

    // Cues
    QString black() const { return pick("Fekete", "Black"); }
    QString logo() const { return pick("Logó", "Logo"); }
    QString breakTitle() const { return pick("Szünet", "Intermission"); }
    QString minutes() const { return pick("perc", "min"); }
    // A logo or slot by its name, else "Logó 1", "Slot 3".
    QString picture(int number) const;
    // Any other number is no picture: it shows black.
    QString logoCue(qint64 number) const;
    QString cover(const Cover &cover) const;
    QString number(const Cue &cue) const;
    QString label(const Cue &cue) const;
    QString title(const Cue &cue) const;
    // Fixed, unlike the button's name: "Logó 1", "Slot 3".
    QString pictureTitle(int number) const;

    // Editor
    QString edit() const { return pick("Szerkesztés", "Edit"); }
    QString newMovie() const { return pick("Új film", "New movie"); }
    QString newMovieMessage() const;
    QString newConcert() const { return pick("Új koncert", "New concert"); }
    QString newConcertMessage() const
    {
        return pick("Az új koncert neve és helye", "Name and place of the new concert");
    }
    QString newConcertName() const { return pick("Koncert", "Concert"); }
    QString typing() const { return pick("Gépelés: a billentyűk a mezőbe mennek", "Typing: keys go to the field"); }
    QString unlockedBanner() const { return pick("KONCERT · SZERKESZTÉS FELOLDVA", "CONCERT · EDITING UNLOCKED"); }
    QString unlockEditing() const { return pick("Szerkesztés feloldása", "Unlock editing"); }
    QString lock() const { return pick("Zárolás", "Lock"); }
    QString confirmDelete(const QString &name) const;
    QString addClip() const { return pick("+ Klip", "+ Clip"); }
    QString addBlack() const { return pick("+ Fekete", "+ Black"); }
    QString addBreak() const { return pick("+ Szünet", "+ Break"); }
    QString addLogo() const { return pick("+ Logó", "+ Logo"); }
    QString addMovie() const { return pick("+ Film", "+ Movie"); }
    QString addClipsMessage() const { return pick("Videofájlok a filmbe", "Video files for the movie"); }
    QString addMovieMessage() const;
    // File type names in the Windows pickers.
    QString videos() const { return pick("Videók", "Videos"); }
    QString picturesAndVideos() const { return pick("Képek és videók", "Images and videos"); }
    QString concertTitle() const { return pick("Koncert címe", "Concert title"); }
    QString movieTitle() const { return pick("Film címe", "Movie title"); }
    QString clipTitle() const { return pick("Cím", "Title"); }
    QString brief() const { return pick("Instrukció", "Brief"); }
    QString briefPlaceholder() const
    {
        return pick("pl. GO a karmester intésére", "e.g. GO on the conductor's upbeat");
    }
    QString plannedEnd() const { return pick("Tervezett vég", "Planned end"); }
    QString tail() const { return pick("Ráhagyás", "Tail"); }
    QString breakText() const { return pick("Szöveg", "Text"); }
    QString breakMinutes() const { return pick("Perc", "Minutes"); }
    QString countdown() const { return pick("Visszaszámlálás", "Countdown"); }
    QString logoNumber() const { return pick("Logó", "Logo"); }
    QString nothingToSet() const { return pick("Nincs mit beállítani", "Nothing to set"); }
    QString pictureName() const { return pick("Név", "Name"); }
    QString pictureFile() const { return pick("Fájl", "File"); }
    QString noPictureFile() const { return pick("nincs fájl", "no file"); }
    QString choosePicture() const { return pick("Választás…", "Choose…"); }
    QString pictureKey() const { return pick("Billentyű", "Key"); }
    QString savedFor() const { return pick("Mentés ide", "Saved for"); }
    QString thisConcertOnly() const { return pick("Csak ez a koncert", "This concert only"); }
    QString everyConcert() const { return pick("Minden koncert (alap)", "Every concert (default)"); }
    QString backToDefault() const { return pick("Vissza az alaphoz", "Back to default"); }
    QString emptyPicture() const { return pick("Kiürítés", "Empty this slot"); }
    QString addPicture() const { return pick("+ Hozzáadás", "+ Add"); }
    QString pictureFileMessage(int number) const;
    QString confirmEmpty(const QString &name) const;
    QString editNotice(const EditNotice &notice) const;

    // Buttons
    QString go() const { return QStringLiteral("GO"); }
    QString play() const { return pick("Lejátszás", "Play"); }
    QString restart() const { return pick("Elejére", "Restart"); }
    QString sound() const { return pick("Hang", "Sound"); }
    QString logosAndSlots() const { return pick("Logók és slotok", "Logos and slots"); }
    QString defaultTag() const { return pick("ALAP", "DEFAULT"); }
    QString concertTag() const { return pick("KONCERT", "CONCERT"); }
    QString loopTag() const { return QStringLiteral("LOOP"); }
    QString emptySlot() const { return pick("üres", "empty"); }

    // Status line
    QString allGood() const { return pick("Minden rendben", "All good"); }
    QString noProjectorStatus() const { return pick("Nincs projektor csatlakoztatva", "No projector connected"); }
    QString cannotPlay(const QString &cue, const QString &reason) const;
    QString pictureUnconfirmed(const QString &cue) const;
    QString problem(const Problem &problem) const;
    QString slotsWithoutKeys(const std::vector<qint64> &missing) const;
    QString showError(const ShowError &error) const;
    QString keyMapError(const KeyMapError &error) const;
    QString loadFailure(LoadFailure failure) const;

    // Last key
    QString action(const KeyResult &result) const;

    // --- Preflight, recovery, logs and the output view (W4) ---
    // The Windows tick list; never saved.
    enum class ManualCheck { doNotDisturb, updates, background, backup };
    QString preflight() const { return pick("Ellenőrzés", "Preflight check"); }
    QString close() const { return pick("Bezárás", "Close"); }
    QString showSection() const { return pick("Műsor", "Show"); }
    QString systemSection() const { return pick("Rendszer", "System"); }
    QString byHand() const { return pick("Kézzel ellenőrizd", "Check by hand"); }
    QString checking() const { return pick("Ellenőrzés…", "Checking…"); }
    QString everyClipPlays(int count) const;
    QString manual(ManualCheck check) const;
    QString finding(const Finding &finding) const;
    QString clipsCannotPlay(int count) const;
    QString warnings(int count) const;
    QString recoverySkipped() const;
    // "Was playing 03 at 2:14"; nullopt cue: nothing was live.
    QString recovered(const std::optional<Cue> &cue, double position) const;
    QString copyLogs() const { return pick("Naplók másolása az Asztalra", "Copy logs to Desktop"); }
    QString logsCopied(const QString &folder) const;
    QString logsNotCopied() const;
    QString copyingLogs() const { return pick("Másolás…", "Copying…"); }
    QString logNotWritten(const QString &file) const;
    QString view() const { return pick("Nézet", "View"); }
    QString presentation(OutputPresentation presentation) const;
    QString confirmPresentation(OutputPresentation presentation) const;
    // Empty while fullscreen: only the rehearsal debug views need a word on the status line.
    QString presentationNotice(OutputPresentation presentation) const;

    // --- The key list, the Advanced view, updates and the Claude command (W6) ---
    QString keys() const { return pick("Billentyűk", "Keys"); }
    QString updateBadge(const AppVersion &version) const;
    QString advanced() const { return pick("HALADÓ", "ADVANCED"); }
    QString version() const { return pick("Verzió", "Version"); }
    QString memory() const { return pick("Memória", "Memory"); }
    QString memory(const QString &now, const QString &launch) const;
    QString cheatSheet() const { return pick("Puskalap", "Cheat sheet"); }
    QString openKeyMap() const { return pick("Billentyűkiosztás megnyitása", "Open key map"); }
    QString goTimings(int count) const;
    QString noGoYet() const { return pick("Még nem volt GO", "No GO yet"); }
    QString timings(const TimingStats &stats) const;
    QString stressTest() const { return pick("Stresszteszt", "Stress test"); }
    QString switches() const { return pick("váltás", "switches"); }
    QString start() const { return pick("Indítás", "Start"); }
    QString stop() const { return pick("Leállítás", "Stop"); }
    QString stressRunning() const { return pick("fut, bármelyik billentyű leállítja", "running, any key stops it"); }
    QString stressDone() const { return pick("kész", "done"); }
    QString stressStopped() const { return pick("leállítva", "stopped"); }
    QString stressRehearsalOnly() const;
    QString updates() const { return pick("Frissítések", "Updates"); }
    QString checkForUpdates() const { return pick("Frissítések keresése", "Check for updates"); }
    QString checkingForUpdates() const { return pick("Keresés...", "Checking..."); }
    QString upToDate(const std::optional<AppVersion> &version) const;
    QString updateAvailable(const AppVersion &version) const;
    QString updateFailed(const Update::Failure &failure) const;
    // Labelled as PowerShell: cmd.exe would read the line differently.
    QString claudeCodeCommand() const;
    QString copyCommand() const { return pick("Másolás", "Copy"); }
    QString copied() const { return pick("Kimásolva", "Copied"); }
    // The exe runs from a zip or %TEMP%, so the command would point at a path that goes away.
    QString extractFirst() const;
    QString logTail(int count) const;
};

// The drill's text in both languages; Hungarian unless options.txt says lang=en. Logs stay English.
namespace Strings {
enum Id {
    Heading,
    KeyHelp,
    LabelTv,
    LabelKeys,
    LabelCover,
    LabelLastKey,
    LabelLastGo,
    LabelStatus,
    LabelGraphics,
    LabelLog,
    TvMissing,
    CoveredBy,
    KeysReach,
    KeysLost,
    CoverNone,
    CoverBlack,
    CoverLogo,
    GoNothingNext,
    GoNotReady,
    GoCannotPlay,
    Playing,
    QuitAgain,
    LogoRefused,
    LoopFailed,
    ParkUnconfirmed,
    NoClips,
    ClipsFrom,
    StatePlaying,
    StatePaused,
    StateEnded,
    StateReady,
    StateLoading,
    StateCannotPlay,
    GraphicsFailed,
    LogMissing,
    DrillStep,
    DrillAnswer,
    DrillAnswerCtrl,
    DrillDone,
    DrillGoCount,
    DrillTimeLeft,
    DrillKeyCount,
    InfoTv,
    InfoRates,
    InfoPower,
    InfoSound,
    InfoOutput,
    Count
};

void setEnglish(bool english);
bool english();
QString get(Id id);
// English whatever the language, for the log.
QString logText(Id id);
// Picks the active language of a pair kept elsewhere (the drill steps).
QString pick(const char *hungarian, const char *english);
} // namespace Strings
