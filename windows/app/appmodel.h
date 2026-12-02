#pragma once

#include "advanced.h"
#include "displays.h"
#include "editmode.h"
#include "engine/player.h"
#include "keyinput.h"
#include "settings.h"
#include "strings.h"
#include "updatechecker.h"

#include "cheatsheet.h"
#include "keymap.h"
#include "outputpresentation.h"
#include "recovery.h"
#include "showdocument.h"
#include "showstate.h"
#include "slots.h"

#include <QObject>
#include <QTimer>
#include <QUrl>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <vector>

class PreflightRunner;
class StateFile;

struct LastKey
{
    KeyChord chord;
    KeyResult result;
};

struct LoadError
{
    QString file;
    LoadFailure failure = LoadFailure::CannotLoad;

    bool warning() const { return failure == LoadFailure::PictureUnconfirmed; }
};

// Nullopt display: automatic, the first other display.
struct OutputChoice
{
    std::optional<quint32> display;

    bool operator==(const OutputChoice &other) const { return display == other.display; }
};

struct Banner
{
    enum class Kind {
        focusLost,
        filePicker,
        typing,
        confirmOutput,
        confirmPresentation,
        confirmDelete,
        confirmEmpty,
        confirm,
        noProjector
    };
    Kind kind = Kind::focusLost;
    OutputChoice output;
    Notice notice;
    // confirmDelete: the item; confirmEmpty: the picture.
    Place place;
    int picture = 0;
    OutputPresentation presentation = OutputPresentation::fullscreen;
};

// Shown from a crash relaunch until the first GO.
struct RecoveryNotice
{
    enum class Kind { recovered, skipped };
    Kind kind = Kind::recovered;
    // The armed cue; nullopt when nothing was live.
    std::optional<int> index;
    double position = 0;
};

// One status line part; the control window colours it.
struct StatusPart
{
    enum class Tone { ok, warn, error, dim };
    QString text;
    Tone tone = Tone::warn;
};

// AppModel.swift: keys to ShowState to the Player, notices, banners, pictures and the output display; EditMode edits.
class AppModel : public QObject
{
    Q_OBJECT
    friend class EditMode;

public:
    static constexpr double noticeSeconds = 5;
    static constexpr int tickMs = 100;

    // clock: seconds on one monotonic clock; tst_app passes its own.
    AppModel(Player *player, Settings *settings, std::function<double()> clock = monotonicSeconds,
             QObject *parent = nullptr);

    // The engine, once it has started; until then, or when graphics failed, a player that plays nothing.
    void setPlayer(Player *player);
    // Ticks the clock; the 100 ms timer of the Mac app.
    void start();
    void tick();

    // --- Keys and clicks ---
    // Returns false for a key the window must not swallow (Alt+F4 closes through closeEvent).
    bool keyPress(const KeyPress &press);
    // receivedAt: the key's time on the model's clock, for the switch timings; nullopt is now.
    void send(const Command &command, const std::optional<KeyChord> &chord = std::nullopt,
              std::optional<double> receivedAt = std::nullopt);
    // Alt+F4 and the close button: one quit press each.
    void requestQuitFromSystem(const QString &reason);
    // Logout and shutdown: refused until the operator's own presses have confirmed the quit, and never a press.
    bool allowsSessionEnd() const;
    void confirmQuitByClick();
    void requestMode(Mode mode);
    void clickPicture(int number);
    void armIndex(int index);
    void parkAt(double seconds);
    void setLang(Lang lang);
    void setFocusLost(bool lost);
    void setFilePickerOpen(bool open);
    // Press twice within the confirm window, like every other choice that changes the projector.
    void pickOutput(const OutputChoice &choice);

    // --- Shows ---
    // Replaces the cue list; the projector keeps whatever it shows until the next GO.
    bool open(const QString &path);
    void replaceCues(std::vector<Cue> cues);
    // Crash recovery (W4): the mode was confirmed before the crash.
    void restoreMode(Mode mode);

    // --- Engine and display events ---
    void armedReady(Slot slot, const QString &file, double duration);
    void liveEnded(Slot slot);
    void loadFailed(const QString &file, LoadFailure failure);
    void loopFailed();
    void outputChanged(const OutputStatus &status, const std::vector<DisplayChoice> &displays,
                       std::optional<quint32> outputDisplay);
    void setAudioDevice(const QString &device);
    void graphicsFailed(const QString &reason);

    // --- What the control window shows ---
    const ShowState &state() const { return m_state; }
    const std::optional<ShowDocument> &document() const { return m_document; }
    const KeyMap &keyMap() const { return m_keyMap; }
    Texts texts() const;
    Lang lang() const { return m_lang; }
    std::optional<QString> title() const;
    std::optional<Slot> liveSlot() const;
    std::optional<Clip> liveClip() const;
    const std::vector<std::optional<Picture>> &pictures() const { return m_pictures; }
    const SlotSet &defaultSlots() const { return m_defaultSlots; }
    const std::set<qint64> &showablePictures() const { return m_showable; }
    std::optional<Banner> banner() const;
    std::vector<StatusPart> status() const;
    const std::optional<LastKey> &lastKey() const { return m_lastKey; }
    std::optional<Notice> pending() const { return m_pending; }
    const std::optional<OutputStatus> &output() const { return m_output; }
    const std::vector<DisplayChoice> &displays() const { return m_displays; }
    std::optional<quint32> outputDisplay() const { return m_outputDisplay; }
    bool automaticOutput() const { return m_settings->outputIdentity().isEmpty(); }
    QString audioDevice() const { return m_audioDevice; }
    std::optional<PlayTime> liveTime() const { return m_liveTime; }
    std::optional<PlayTime> armedTime() const { return m_armedTime; }
    std::optional<QString> breakCountdown() const { return m_breakCountdown; }
    const std::vector<Problem> &problems() const { return m_problems; }
    const std::vector<LoadError> &loadErrors() const { return m_loadErrors; }
    std::optional<double> duration(const QString &file) const;
    std::optional<Cue> cue(const QString &file) const;
    bool quitConfirmed() const { return m_quitConfirmed; }
    EditMode &editor() { return m_editor; }
    const EditMode &editor() const { return m_editor; }

    // --- Preflight, crash recovery and the output view (W4) ---
    // Null in tests that leave the probes out.
    void setPreflight(PreflightRunner *runner);
    PreflightRunner *preflight() const { return m_preflight; }
    void setStateFile(StateFile *file) { m_stateFile = file; }
    // Opens the plan's show; a recovery arms what was live where it was. recoveries: written until the first GO.
    void launch(const LaunchPlan &plan, qint64 recoveries);
    void saveState(bool cleanExit = false);
    void checkSystem();
    // The preflight panel opening: the system again, and any clip libmpv did not answer for.
    void checkAgain();
    const std::optional<RecoveryNotice> &recoveryNotice() const { return m_recoveryNotice; }
    std::set<int> blockedCues() const;
    // Never saved, so every launch, a crash recovery included, starts fullscreen.
    OutputPresentation presentation() const { return m_presentation; }
    OutputPresentation effectivePresentation() const { return ::effectivePresentation(m_presentation, m_state.mode()); }
    // Rehearsal debugging; press twice like the display chips, because it changes the projector.
    void pickPresentation(OutputPresentation presentation);

    // --- The key list, the Advanced view and updates (W6) ---
    Advanced &advanced() { return m_advanced; }
    const Advanced &advanced() const { return m_advanced; }
    UpdateChecker &updates() { return m_updates; }
    const UpdateChecker &updates() const { return m_updates; }
    // Opens a file or a link in its default app; tests pass their own.
    void setOpener(std::function<bool(const QUrl &)> opener) { m_opener = std::move(opener); }
    // The ? list and the printable page: the active map in Windows key names.
    std::vector<CheatSheet::Section> keySections() const;
    QString cheatSheetHtml() const;
    // These hand the focus to the browser or Explorer, so rehearsal only.
    void openCheatSheet();
    void revealKeyMap();
    void checkForUpdates();
    // The badge: rehearsal only, a newer release with a Windows zip.
    std::optional<std::pair<AppVersion, QString>> availableUpdate() const;
    void openUpdate();

signals:
    void changed();
    // A confirmed quit; the window closes and the app ends.
    void quit();
    // A confirmed output pick, saved in settings.json; the watcher places the output again.
    void outputPicked();
    void languageChanged();
    // What the output window shows now: fullscreen, in a window or nothing.
    void presentationChanged(OutputPresentation presentation);

private:
    void loadKeyMap();
    void loadDefaultSlots();
    void run(const Effects &effects, const QString &label, std::optional<double> receivedAt = std::nullopt);
    void showNotice(const Notice &notice);
    void refreshPictures(bool retry = false);
    void refreshShowable();
    void syncMode();
    void removeProblems(Problem::Kind kind);

    Player *m_player;
    Settings *m_settings;
    std::function<double()> m_clock;
    QTimer m_timer;
    KeyMap m_keyMap = KeyMap::standard();
    std::vector<qint64> m_slotsWithoutKeys;
    SlotSet m_defaultSlots;
    std::optional<ShowDocument> m_document;
    std::vector<std::optional<Picture>> m_pictures;
    std::set<qint64> m_showable;
    Lang m_lang;
    bool m_focusLost = false;
    bool m_filePickerOpen = false;
    ShowState m_state;
    std::optional<LastKey> m_lastKey;
    std::optional<Notice> m_notice;
    double m_noticeAt = 0;
    std::optional<Notice> m_pending;
    std::optional<OutputChoice> m_outputPending;
    double m_outputPendingUntil = 0;
    std::vector<Problem> m_problems;
    std::vector<LoadError> m_loadErrors;
    std::map<QString, double> m_durations;
    std::optional<OutputStatus> m_output;
    std::vector<DisplayChoice> m_displays;
    std::optional<quint32> m_outputDisplay;
    QString m_audioDevice;
    std::optional<PlayTime> m_liveTime;
    std::optional<PlayTime> m_armedTime;
    std::optional<QString> m_breakCountdown;
    Mode m_appliedMode = Mode::rehearsal;
    bool m_quitConfirmed = false;

    // --- W4 ---
    void checkShow();
    // Picture `number`'s file is probed again; its length is learnt again.
    void forgetProbe(int number);
    void applyPresentation(const QString &reason);

    PreflightRunner *m_preflight = nullptr;
    StateFile *m_stateFile = nullptr;
    std::optional<RecoveryNotice> m_recoveryNotice;
    qint64 m_recoveries = 0;
    // Until it opens, the state file holds the only copy of what to recover.
    std::optional<QString> m_launchPath;
    double m_stateSavedAt = 0;
    OutputPresentation m_presentation = OutputPresentation::fullscreen;
    OutputPresentation m_appliedPresentation = OutputPresentation::fullscreen;
    std::optional<OutputPresentation> m_presentationPending;
    double m_presentationPendingUntil = 0;
    EditMode m_editor{this};

    // --- W6 ---
    Advanced m_advanced;
    UpdateChecker m_updates;
    std::function<bool(const QUrl &)> m_opener;
    // Set while the stress runner presses, so only the operator's own clicks stop it.
    bool m_stressPress = false;
};
