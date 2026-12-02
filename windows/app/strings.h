#pragma once

#include "engine/player.h"
#include "keymap.h"
#include "lang.h"
#include "showloader.h"
#include "slots.h"

#include <QString>
#include <optional>
#include <vector>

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
    enum class Kind { command, advanced, nothing };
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
