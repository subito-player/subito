#pragma once

#include "displays.h"
#include "preflight.h"

#include <QObject>
#include <QStringList>
#include <QThreadPool>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <vector>

class QScreen;

// PreflightRunner.swift on libmpv and Win32: what a file and the system look like to the show.
namespace Probe {

constexpr int timeoutMs = 10000;

// libmpv with no picture or sound out; blocks. nullopt: no answer in `timeout` ms or `stop` set, so not checked.
std::optional<ClipProbe> clip(const QString &file, const std::atomic<bool> *stop = nullptr, int timeout = timeoutMs);
// Decodes, as the engine does before a picture can cover.
bool image(const QString &file);
// Every file at once, one thread per core; files libmpv did not answer for go to `unchecked`.
Probes all(const QStringList &files, std::set<QString> *unchecked);
// Hz and the Hz list from the output's screen; power and sound from Windows.
SystemProbe system(const std::optional<OutputStatus> &output, QScreen *outputScreen);
// One log line.
QString describe(const QString &file, const ClipProbe &probe);

} // namespace Probe

// Preflight's rules as the Windows app applies them: the shared core plus what differs here.
namespace WindowsPreflight {

// A clip libmpv plays in a container the Mac app cannot (MKV, WebM, AVI and the other ffmpeg ones): yellow.
std::vector<Finding> windowsOnly(const std::vector<Cue> &cues, const Probes &probes);
// Cue findings in cue order, Windows-only ones among them, then the pictures'. An unchecked clip has only notChecked.
std::vector<Finding> show(const std::vector<Cue> &cues, const std::vector<std::optional<Picture>> &pictures,
                          const Probes &probes, const std::set<QString> &images, const std::set<QString> &failedLoops,
                          const std::set<QString> &unchecked = {});
// Without the separate Spaces check, a macOS setting.
std::vector<Finding> system(const SystemProbe &probe);

} // namespace WindowsPreflight

// The app's show and system checks; probes run off the GUI thread and are kept per file.
class PreflightRunner : public QObject
{
    Q_OBJECT

public:
    using ClipProber = std::function<std::optional<ClipProbe>(const QString &, const std::atomic<bool> *)>;
    using SystemProber = std::function<SystemProbe(const std::optional<OutputStatus> &)>;

    PreflightRunner(ClipProber clip, SystemProber system, QObject *parent = nullptr);
    ~PreflightRunner() override;

    // Probes the files not probed yet, an unchecked one again; until its probe arrives a clip shows no finding.
    void checkShow(const std::vector<Cue> &cues, const std::vector<std::optional<Picture>> &pictures,
                   const std::function<bool(int)> &showable);
    // A new show is probed afresh, never judged by an old probe; the old show's probes are dropped or stopped.
    void forget();
    // One file: an edit added it or a picture picked it, so a fixed or re-exported file is probed again.
    void forget(const QString &file);
    void checkSystem(const std::optional<OutputStatus> &output);

    const std::vector<Finding> &showFindings() const { return m_showFindings; }
    const std::vector<Finding> &systemFindings() const { return m_systemFindings; }
    bool checking() const { return !m_pending.empty(); }
    std::set<int> blockedCues() const;
    std::optional<double> duration(const QString &file) const;

signals:
    void changed();

private:
    void probed(quint64 generation, const QString &file, const std::optional<ClipProbe> &probe);
    void evaluate();

    ClipProber m_clip;
    SystemProber m_system;
    QThreadPool m_pool;
    // The current show's; forget() sets it for the probes still running and starts a new one.
    std::shared_ptr<std::atomic<bool>> m_stop = std::make_shared<std::atomic<bool>>(false);
    // Bumped by forget(), so a probe of the previous show never lands.
    quint64 m_generation = 0;
    Probes m_probes;
    std::set<QString> m_pending;
    std::set<QString> m_unchecked;
    int m_batch = 0;
    std::vector<Cue> m_cues;
    std::vector<std::optional<Picture>> m_pictures;
    std::set<QString> m_images;
    std::set<QString> m_failedLoops;
    std::vector<Finding> m_showFindings;
    std::vector<Finding> m_systemFindings;
};
