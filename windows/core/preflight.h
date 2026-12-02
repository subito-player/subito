#pragma once

#include "showloader.h"
#include "slots.h"

#include <QString>
#include <map>
#include <optional>
#include <set>
#include <vector>

// One file as the headless probe sees it.
struct ClipProbe
{
    bool exists = false;
    bool playable = false;
    int width = 0;
    int height = 0;
    double fps = 0;
    // FourCC, e.g. "avc1".
    QString codec;
    double duration = 0;
    bool hasVideo = false;
    bool hasAudio = false;
};

struct SystemProbe
{
    bool projector = true;
    QString projectorName;
    bool mirrored = false;
    // 0 when the system does not report it.
    double refreshHz = 0;
    std::vector<double> availableHz;
    bool onBattery = false;
    bool spansDisplays = false;
    QString soundDevice;
    bool soundToDisplay = false;
};

enum class Severity { ok, warn, block };

QString severityName(Severity severity);

struct Finding
{
    enum class Kind {
        fileMissing,
        notPlayable,
        noVideo,
        size,
        frameRate,
        length,
        plannedEnd,
        logo,
        slot,
        logoNumber,
        // Only `--check` reports these: an empty show is normal while editing, a broken default set is a problem.
        emptyShow,
        defaultSet,
        projector,
        mirrored,
        refreshRate,
        betterRefreshRate,
        power,
        spaces,
        sound,
        // Windows only, no Swift case: a clip libmpv plays that the Mac app cannot (MKV, WebM, AVI).
        windowsOnly,
        // Windows only, no Swift case: libmpv gave no answer in time, so the clip is checked again next time.
        notChecked,
    };
    static constexpr Kind lastKind = Kind::notChecked;

    Severity severity = Severity::ok;
    std::optional<int> cueIndex;
    Kind kind = Kind::fileMissing;
    // Numbers and file names only, so it reads the same in every language.
    QString detail;

    static QString kindName(Kind kind);
    bool operator==(const Finding &other) const
    {
        return severity == other.severity && cueIndex == other.cueIndex && kind == other.kind && detail == other.detail;
    }
};

// Probes and image sets are keyed by the resolved path, as the cues and pictures name them.
using Probes = std::map<QString, ClipProbe>;

namespace Preflight {

constexpr int width = 1920;
constexpr int height = 1080;
constexpr double filmRate = 23.976;
constexpr double frameRateTolerance = 0.01;
// 1 s plus one frame, so the 1 s fade of an own export never warns on frame rounding.
constexpr double lengthTolerance = 1.05;

std::vector<Finding> evaluate(const Clip &clip, const ClipProbe &probe);
// A cue whose file was never probed counts as missing; a logo cue shows only Logo 1 or 2, else black.
std::vector<Finding> evaluate(const std::vector<Cue> &cues, const Probes &probes,
                              const std::vector<std::optional<LogoFile>> &logos);
// Only a warning: its cover press is refused and a logo cue shows black; `images` holds the decoded images.
std::vector<Finding> evaluate(const std::vector<std::optional<Picture>> &pictures, const std::set<QString> &images,
                              const Probes &probes, const std::set<QString> &failedLoops = {});
// Picture numbers, 1-based, whose image decoded or whose loop neither failed its probe nor its player.
std::set<int> showable(const std::vector<std::optional<Picture>> &pictures, const std::set<QString> &images,
                       const Probes &probes, const std::set<QString> &failedLoops = {});
std::vector<Finding> evaluate(const SystemProbe &probe);
// Exact film-rate multiples first, then their whole-number twins, then 60; never 120 or 165.
std::optional<double> recommendedRate(const std::vector<double> &available);

} // namespace Preflight
