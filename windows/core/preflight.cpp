#include "preflight.h"

#include "paths.h"

#include <algorithm>
#include <cmath>
#include <iterator>

QString severityName(Severity severity)
{
    switch (severity) {
    case Severity::ok:
        return QStringLiteral("ok");
    case Severity::warn:
        return QStringLiteral("warn");
    case Severity::block:
        break;
    }
    return QStringLiteral("block");
}

QString Finding::kindName(Kind kind)
{
    static const char *const names[] = {"fileMissing", "notPlayable", "noVideo",     "size",
                                        "frameRate",   "length",      "plannedEnd",  "logo",
                                        "slot",        "logoNumber",  "emptyShow",   "defaultSet",
                                        "projector",   "mirrored",    "refreshRate", "betterRefreshRate",
                                        "power",       "spaces",      "sound",       "windowsOnly",
                                        "notChecked"};
    static_assert(std::size(names) == size_t(lastKind) + 1);
    return QLatin1String(names[size_t(kind)]);
}

namespace Preflight {

static const double preferredRates[] = {24000.0 / 1001, 48000.0 / 1001, 72000.0 / 1001, 24, 48, 72, 60};
static const double rateMatch = 0.01;

static QString hz(double rate)
{
    return QString::asprintf("%.5g", rate);
}

// m:ss.s, clamped so a NaN or a huge value never overflows.
static QString clock(double seconds)
{
    const double value = std::isfinite(seconds) ? std::min(std::max(seconds, 0.0), 359999.0) : 0;
    const long long tenths = std::llround(value * 10);
    return QString::asprintf("%lld:%02lld.%lld", tenths / 600, tenths / 10 % 60, tenths % 10);
}

std::vector<Finding> evaluate(const Clip &clip, const ClipProbe &probe)
{
    if (!probe.exists)
        return {{Severity::block, std::nullopt, Finding::Kind::fileMissing, clip.file}};
    if (!probe.playable)
        return {{Severity::block, std::nullopt, Finding::Kind::notPlayable, clip.file}};
    if (!probe.hasVideo)
        return {{Severity::block, std::nullopt, Finding::Kind::noVideo, clip.file}};
    std::vector<Finding> findings;
    if (probe.width != width || probe.height != height) {
        findings.push_back({Severity::warn, std::nullopt, Finding::Kind::size,
                            QString::number(probe.width) + 'x' + QString::number(probe.height)});
    }
    if (std::fabs(probe.fps - filmRate) > frameRateTolerance)
        findings.push_back({Severity::warn, std::nullopt, Finding::Kind::frameRate, hz(probe.fps) + " fps"});
    if (clip.plannedEndS && clip.tailS &&
        std::fabs(probe.duration - (*clip.plannedEndS + *clip.tailS)) > lengthTolerance) {
        findings.push_back({Severity::warn, std::nullopt, Finding::Kind::length,
                            clock(probe.duration) + " / " + clock(*clip.plannedEndS + *clip.tailS)});
    }
    if (clip.plannedEndS && *clip.plannedEndS > probe.duration) {
        findings.push_back({Severity::warn, std::nullopt, Finding::Kind::plannedEnd,
                            clock(*clip.plannedEndS) + " / " + clock(probe.duration)});
    }
    return findings;
}

std::vector<Finding> evaluate(const std::vector<Cue> &cues, const Probes &probes,
                              const std::vector<std::optional<LogoFile>> &logos)
{
    std::vector<Finding> findings;
    for (size_t index = 0; index < cues.size(); ++index) {
        const Cue &cue = cues[index];
        if (cue.kind == Cue::Kind::clip) {
            const auto probe = probes.find(cue.url);
            for (Finding finding : evaluate(cue.clip, probe == probes.end() ? ClipProbe() : probe->second)) {
                finding.cueIndex = int(index);
                findings.push_back(finding);
            }
        } else if (cue.kind == Cue::Kind::logo &&
                   (cue.logo < 1 || cue.logo > logoCount || size_t(cue.logo) > logos.size() || !logos[cue.logo - 1])) {
            findings.push_back({Severity::warn, int(index), Finding::Kind::logoNumber, QString::number(cue.logo)});
        }
    }
    return findings;
}

// A loop is judged like a clip; one not probed yet waits, as a clip does.
static bool shows(const LogoFile &logo, const std::set<QString> &images, const Probes &probes,
                  const std::set<QString> &failedLoops)
{
    if (logo.kind == LogoFile::Kind::image)
        return images.count(logo.url) > 0;
    if (failedLoops.count(logo.url))
        return false;
    const auto probe = probes.find(logo.url);
    if (probe == probes.end())
        return true;
    const std::vector<Finding> findings = evaluate(Clip{paths::fileName(logo.url)}, probe->second);
    return std::none_of(findings.begin(), findings.end(),
                        [](const Finding &finding) { return finding.severity == Severity::block; });
}

std::set<int> showable(const std::vector<std::optional<Picture>> &pictures, const std::set<QString> &images,
                       const Probes &probes, const std::set<QString> &failedLoops)
{
    std::set<int> numbers;
    for (size_t index = 0; index < pictures.size(); ++index) {
        if (pictures[index] && shows(pictures[index]->file, images, probes, failedLoops))
            numbers.insert(int(index) + 1);
    }
    return numbers;
}

std::vector<Finding> evaluate(const std::vector<std::optional<Picture>> &pictures, const std::set<QString> &images,
                              const Probes &probes, const std::set<QString> &failedLoops)
{
    const std::set<int> shown = showable(pictures, images, probes, failedLoops);
    std::vector<Finding> findings;
    for (size_t index = 0; index < pictures.size(); ++index) {
        const int number = int(index) + 1;
        const std::optional<Picture> &picture = pictures[index];
        if (!picture || shown.count(number))
            continue;
        const QString file = paths::fileName(picture->file.url);
        if (number > logoCount) {
            findings.push_back({Severity::warn, std::nullopt, Finding::Kind::slot,
                                Pictures::slotName(picture, number) + " · " + file});
        } else {
            const QString name = picture->name.isEmpty() ? QString::number(number) : picture->name;
            findings.push_back({Severity::warn, std::nullopt, Finding::Kind::logo, name + " · " + file});
        }
    }
    return findings;
}

std::optional<double> recommendedRate(const std::vector<double> &available)
{
    for (const double preferred : preferredRates) {
        const auto match = std::find_if(available.begin(), available.end(),
                                        [&](double rate) { return std::fabs(rate - preferred) < rateMatch; });
        if (match != available.end())
            return *match;
    }
    return std::nullopt;
}

// Informational only: the app never changes display modes.
static Finding refreshRate(const SystemProbe &probe)
{
    std::vector<double> sorted = probe.availableHz;
    std::sort(sorted.begin(), sorted.end());
    std::vector<double> rates;
    QStringList names;
    for (const double rate : sorted) {
        const bool known =
            std::any_of(rates.begin(), rates.end(), [&](double other) { return std::fabs(other - rate) < rateMatch; });
        if (rate > 0 && !known) {
            rates.push_back(rate);
            names.append(hz(rate));
        }
    }
    const QString list = rates.empty() ? QString() : " (" + names.join(QLatin1String(", ")) + ')';
    if (probe.refreshHz <= 0)
        return {Severity::ok, std::nullopt, Finding::Kind::refreshRate, "? Hz" + list};
    const QString current = hz(probe.refreshHz) + " Hz";
    const std::optional<double> best = recommendedRate(rates);
    if (best && std::fabs(*best - probe.refreshHz) >= rateMatch) {
        return {Severity::ok, std::nullopt, Finding::Kind::betterRefreshRate,
                current + " → " + hz(*best) + " Hz" + list};
    }
    return {Severity::ok, std::nullopt, Finding::Kind::refreshRate, current + list};
}

std::vector<Finding> evaluate(const SystemProbe &probe)
{
    std::vector<Finding> findings;
    if (!probe.projector) {
        findings.push_back({Severity::block, std::nullopt, Finding::Kind::projector, {}});
    } else {
        findings.push_back({probe.mirrored ? Severity::block : Severity::ok, std::nullopt,
                            probe.mirrored ? Finding::Kind::mirrored : Finding::Kind::projector, probe.projectorName});
        findings.push_back(refreshRate(probe));
    }
    findings.push_back({probe.onBattery ? Severity::warn : Severity::ok, std::nullopt, Finding::Kind::power, {}});
    findings.push_back({probe.spansDisplays ? Severity::warn : Severity::ok, std::nullopt, Finding::Kind::spaces, {}});
    findings.push_back(
        {probe.soundToDisplay ? Severity::warn : Severity::ok, std::nullopt, Finding::Kind::sound, probe.soundDevice});
    return findings;
}

} // namespace Preflight
