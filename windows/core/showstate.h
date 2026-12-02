#pragma once

#include "models.h"
#include "showloader.h"

#include <QString>
#include <optional>
#include <set>
#include <vector>

enum class Slot { a, b };

struct Cover
{
    enum class Kind { black, logo };
    Kind kind = Kind::black;
    qint64 number = 0;

    static Cover black() { return {}; }
    static Cover logo(qint64 number) { return {Kind::logo, number}; }
    bool operator==(const Cover &other) const { return kind == other.kind && number == other.number; }
    bool operator!=(const Cover &other) const { return !(*this == other); }
};

struct Base
{
    enum class Kind { black, logo, breakScreen, clip };
    Kind kind = Kind::black;
    qint64 number = 0;
    BreakItem item;
    // Seconds on the clock `handle` gets.
    double startedAt = 0;
    Slot slot = Slot::a;

    static Base black() { return {}; }
    static Base logo(qint64 number) { return {Kind::logo, number}; }
    static Base breakScreen(const BreakItem &item, double startedAt) { return {Kind::breakScreen, 0, item, startedAt}; }
    static Base clip(Slot slot) { return {Kind::clip, 0, {}, 0, slot}; }
    bool operator==(const Base &other) const
    {
        return kind == other.kind && number == other.number && item == other.item && startedAt == other.startedAt &&
               slot == other.slot;
    }
};

enum class Mode { rehearsal, concert };

QString modeName(Mode mode);
std::optional<Mode> modeNamed(const QString &name);

struct Command
{
    enum class Kind {
        go,
        playPause,
        toggleCover,
        seekLive,
        restartLive,
        parkArmed,
        parkArmedAt,
        armNext,
        armPrevious,
        armNumber,
        arm,
        toggleMute,
        requestMode,
        // Concert only: press twice; switching mode or lockEditing locks it again.
        unlockEditing,
        lockEditing,
        requestQuit,
        // Concert only: the click on the quit banner after two quit presses.
        confirmQuitByClick,
        // Also the engine's report that a park seek landed on the armed clip.
        armedReady,
        liveEnded,
    };
    Kind kind = Kind::go;
    Cover cover;
    // seekLive and parkArmed: the step; parkArmedAt: the target; armedReady: the duration.
    double seconds = 0;
    // armNumber: the clip number; arm: the cue index.
    qint64 number = 0;
    Mode mode = Mode::rehearsal;
    Slot slot = Slot::a;
    QString file;

    static Command toggleCover(Cover cover) { return {Kind::toggleCover, cover}; }
    static Command seekLive(double by) { return {Kind::seekLive, {}, by}; }
    static Command parkArmed(double by) { return {Kind::parkArmed, {}, by}; }
    static Command parkArmedAt(double time) { return {Kind::parkArmedAt, {}, time}; }
    static Command armNumber(qint64 number) { return {Kind::armNumber, {}, 0, number}; }
    static Command arm(qint64 index) { return {Kind::arm, {}, 0, index}; }
    static Command requestMode(Mode mode) { return {Kind::requestMode, {}, 0, 0, mode}; }
    static Command armedReady(Slot slot, const QString &file, double duration)
    {
        return {Kind::armedReady, {}, duration, 0, Mode::rehearsal, slot, file};
    }
    static Command liveEnded(Slot slot) { return {Kind::liveEnded, {}, 0, 0, Mode::rehearsal, slot}; }
    bool operator==(const Command &other) const;
};

struct Notice
{
    enum class Kind {
        nothingArmed,
        armedNotReady,
        soundLockedInConcert,
        confirmUnmute,
        confirmMode,
        confirmUnlock,
        confirmQuit,
        confirmQuitClick,
        // A cover press the app refused (refusesCover), by picture number.
        pictureEmpty,
        pictureCannotLoad,
    };
    Kind kind = Kind::nothingArmed;
    Mode mode = Mode::rehearsal;
    qint64 picture = 0;
    QString file;

    bool operator==(const Notice &other) const
    {
        return kind == other.kind && mode == other.mode && picture == other.picture && file == other.file;
    }
    bool operator!=(const Notice &other) const { return !(*this == other); }
};

struct Effect
{
    enum class Kind { load, seekTo, seekBy, play, pause, show, setCover, setMuted, notice, quit };
    Kind kind = Kind::quit;
    Slot slot = Slot::a;
    QString file;
    // load: the start; seekTo: the target; seekBy: the step.
    double time = 0;
    Base base;
    std::optional<Cover> cover;
    bool muted = false;
    Notice notice;

    static Effect load(Slot slot, const QString &file, double at) { return {Kind::load, slot, file, at}; }
    static Effect seekTo(Slot slot, double time) { return {Kind::seekTo, slot, {}, time}; }
    static Effect seekBy(Slot slot, double delta) { return {Kind::seekBy, slot, {}, delta}; }
    static Effect play(Slot slot) { return {Kind::play, slot}; }
    static Effect pause(Slot slot) { return {Kind::pause, slot}; }
    static Effect show(const Base &base) { return {Kind::show, Slot::a, {}, 0, base}; }
    static Effect setCover(std::optional<Cover> cover) { return {Kind::setCover, Slot::a, {}, 0, {}, cover}; }
    static Effect setMuted(bool muted) { return {Kind::setMuted, Slot::a, {}, 0, {}, {}, muted}; }
    static Effect showNotice(const Notice &notice) { return {Kind::notice, Slot::a, {}, 0, {}, {}, false, notice}; }
    static Effect quit() { return {}; }
};

using Effects = std::vector<Effect>;

// Times are seconds on any one clock; the vectors start at 0.
class ShowState
{
public:
    static constexpr double confirmWindow = 3;
    static constexpr double quitClickWindow = 5;
    static constexpr double parkEndMargin = 0.5;
    static constexpr double logoFade = 0.5;

    // Only a logo coming over the picture or leaving it fades; GO, black and logo-to-logo swaps cut.
    static bool fadesCover(const std::optional<Cover> &from, const std::optional<Cover> &to, bool withGo);
    // A stray press must never black out the show: a cover comes on only over a picture that loaded; off always works.
    static bool refusesCover(const Command &command, const std::optional<Cover> &cover,
                             const std::set<qint64> &showable);

    explicit ShowState(std::vector<Cue> cues = {}) : m_cues(std::move(cues)) {}

    const std::vector<Cue> &cues() const { return m_cues; }
    std::optional<int> liveIndex() const { return m_liveIndex; }
    std::optional<int> armedIndex() const { return m_armedIndex; }
    double armedAt() const { return m_armedAt; }
    bool armedReady() const { return m_armedReady; }
    const Base &base() const { return m_base; }
    const std::optional<Cover> &cover() const { return m_cover; }
    bool livePlaying() const { return m_livePlaying; }
    Mode mode() const { return m_mode; }
    bool muted() const { return m_muted; }
    bool editUnlocked() const { return m_editUnlocked; }
    const std::optional<Notice> &pending() const { return m_pending; }

    // A press the app refuses before `handle` is still a press, so it cancels a pending confirmation the same way.
    void cancelPending();
    std::optional<Notice> activePending(double now) const;
    bool canEdit() const { return m_mode == Mode::rehearsal || m_editUnlocked; }
    // Covered or not; a paused or ended clip is not running.
    bool liveClipRunning() const { return liveSlot() && m_livePlaying; }
    // The slot the armed clip loads into, so a preview can show that player; nullopt unless a clip is armed.
    std::optional<Slot> armedSlot() const;
    // Crash recovery: the mode was confirmed before the crash, and launch is muted anyway.
    void restoreMode(Mode mode) { m_mode = mode; }

    Effects replaceCues(std::vector<Cue> cues);
    // An edit never touches the output: live and armed keep their cues, base, cover and play state stay.
    Effects applyEdit(std::vector<Cue> cues, const std::vector<std::optional<int>> &indexMap);
    Effects handle(const Command &command, double now, std::optional<double> livePosition = std::nullopt);

private:
    std::optional<Slot> liveSlot() const;
    Slot freeSlot() const;
    const Cue *armedClip() const;
    Effects go(double now);
    std::optional<Effects> crossBack(double delta, std::optional<double> position);
    Effects cross();
    Effects arm(std::optional<int> index);
    Effects armIfValid(qint64 index);
    Effects armClip(qint64 number);
    Effects park(double time);
    double clampArmed(double time) const;
    Effects toggleMute(double now);
    Effects requestMode(Mode mode, double now);
    bool confirm(const Notice &notice, double now);

    std::vector<Cue> m_cues;
    std::optional<int> m_liveIndex;
    std::optional<int> m_armedIndex;
    double m_armedAt = 0;
    bool m_armedReady = false;
    Base m_base;
    std::optional<Cover> m_cover;
    bool m_livePlaying = false;
    Mode m_mode = Mode::rehearsal;
    bool m_muted = true;
    bool m_editUnlocked = false;
    std::optional<Notice> m_pending;
    std::optional<double> m_pendingUntil;
    std::optional<double> m_armedDuration;
    bool m_liveAtEnd = false;
    // A rehearsal Left past 0:00 armed the previous clip; it goes live once its parked frame is ready.
    bool m_crossing = false;
};
