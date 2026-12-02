#include "preflightrunner.h"

#include "log.h"
#include "paths.h"
#include "platform/platform.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImageReader>
#include <QMutex>
#include <algorithm>
#include <memory>
#include <mpv/client.h>

namespace {
double number(mpv_handle *mpv, const char *name)
{
    double value = 0;
    return mpv_get_property(mpv, name, MPV_FORMAT_DOUBLE, &value) >= 0 ? value : 0;
}

qint64 integer(mpv_handle *mpv, const char *name)
{
    int64_t value = 0;
    return mpv_get_property(mpv, name, MPV_FORMAT_INT64, &value) >= 0 ? value : 0;
}

QString text(mpv_handle *mpv, const QByteArray &name)
{
    char *value = mpv_get_property_string(mpv, name.constData());
    const QString result = value ? QString::fromUtf8(value) : QString();
    mpv_free(value);
    return result;
}

bool flag(mpv_handle *mpv, const char *name)
{
    int value = 0;
    return mpv_get_property(mpv, name, MPV_FORMAT_FLAG, &value) >= 0 && value;
}

void readTracks(mpv_handle *mpv, ClipProbe *probe)
{
    probe->duration = number(mpv, "duration");
    // The selected video track exists only when its decoder started; cover art is no picture.
    probe->hasVideo = integer(mpv, "current-tracks/video/id") > 0 && !flag(mpv, "current-tracks/video/albumart");
    if (probe->hasVideo) {
        probe->width = int(integer(mpv, "current-tracks/video/demux-w"));
        probe->height = int(integer(mpv, "current-tracks/video/demux-h"));
        probe->fps = number(mpv, "current-tracks/video/demux-fps");
        probe->codec = text(mpv, "current-tracks/video/codec");
    }
    const qint64 count = integer(mpv, "track-list/count");
    for (qint64 index = 0; index < count && !probe->hasAudio; ++index)
        probe->hasAudio = text(mpv, "track-list/" + QByteArray::number(index) + "/type") == QLatin1String("audio");
}
} // namespace

namespace Probe {

std::optional<ClipProbe> clip(const QString &file, const std::atomic<bool> *stop, int timeout)
{
    ClipProbe probe;
    const QString path = paths::existing(file);
    if (path.isEmpty() || !QFileInfo(path).isFile())
        return probe;
    probe.exists = true;
    const std::unique_ptr<mpv_handle, void (*)(mpv_handle *)> mpv(mpv_create(), mpv_terminate_destroy);
    if (!mpv)
        return probe;
    // Audio is listed but never decoded; video is decoded only far enough to know its decoder starts.
    const char *options[][2] = {
        {"vo", "null"},          {"ao", "null"},     {"aid", "no"},      {"sid", "no"},
        {"pause", "yes"},        {"idle", "yes"},    {"hwdec", "no"},    {"config", "no"},
        {"load-scripts", "no"},  {"ytdl", "no"},     {"terminal", "no"}, {"input-default-bindings", "no"},
        {"audio-display", "no"}, {"osd-level", "0"},
    };
    for (const auto &[name, value] : options)
        mpv_set_option_string(mpv.get(), name, value);
    if (mpv_initialize(mpv.get()) < 0)
        return probe;
    const QByteArray native = QDir::toNativeSeparators(path).toUtf8();
    const char *command[] = {"loadfile", native.constData(), nullptr};
    if (mpv_command(mpv.get(), command) < 0)
        return probe;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeout && !(stop && *stop)) {
        const mpv_event *event = mpv_wait_event(mpv.get(), 0.1);
        if (event->event_id == MPV_EVENT_END_FILE)
            return probe;
        if (event->event_id == MPV_EVENT_FILE_LOADED) {
            probe.playable = true;
            readTracks(mpv.get(), &probe);
            return probe;
        }
    }
    return std::nullopt;
}

bool image(const QString &file)
{
    const QString path = paths::existing(file);
    if (path.isEmpty())
        return false;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    return !reader.read().isNull();
}

Probes all(const QStringList &files, std::set<QString> *unchecked)
{
    QThreadPool pool;
    QMutex mutex;
    Probes result;
    for (const QString &file : files) {
        pool.start([&, file] {
            const std::optional<ClipProbe> probe = clip(file);
            QMutexLocker lock(&mutex);
            if (probe)
                result[file] = *probe;
            else
                unchecked->insert(file);
        });
    }
    pool.waitForDone();
    return result;
}

SystemProbe system(const std::optional<OutputStatus> &output, QScreen *outputScreen)
{
    SystemProbe probe;
    probe.projector = output && output->attached;
    if (probe.projector) {
        probe.projectorName = output->name;
        probe.mirrored = output->mirrored;
        const Platform::DisplayModes modes = Platform::displayModes(outputScreen);
        probe.refreshHz = modes.current > 0 ? modes.current : output->hz;
        probe.availableHz = modes.available;
    }
    probe.onBattery = Platform::onBattery();
    probe.soundDevice = Platform::audioDevice();
    probe.soundToDisplay = Platform::audioToDisplay();
    return probe;
}

QString describe(const QString &file, const ClipProbe &probe)
{
    return QString("probe %1: exists %2, playable %3, %4x%5, %6 fps, %7, %8 s, video %9, audio %10")
        .arg(paths::fileName(file))
        .arg(probe.exists)
        .arg(probe.playable)
        .arg(probe.width)
        .arg(probe.height)
        .arg(probe.fps)
        .arg(probe.codec)
        .arg(probe.duration)
        .arg(probe.hasVideo)
        .arg(probe.hasAudio);
}

} // namespace Probe

namespace WindowsPreflight {

std::vector<Finding> windowsOnly(const std::vector<Cue> &cues, const Probes &probes)
{
    std::vector<Finding> findings;
    for (size_t index = 0; index < cues.size(); ++index) {
        const Cue &cue = cues[index];
        if (cue.kind != Cue::Kind::clip || ShowLoader::playableExtensions.contains(paths::extension(cue.url).toLower()))
            continue;
        const auto probe = probes.find(cue.url);
        if (probe != probes.end() && probe->second.exists && probe->second.playable && probe->second.hasVideo)
            findings.push_back({Severity::warn, int(index), Finding::Kind::windowsOnly, cue.clip.file});
    }
    return findings;
}

std::vector<Finding> show(const std::vector<Cue> &cues, const std::vector<std::optional<Picture>> &pictures,
                          const Probes &probes, const std::set<QString> &images, const std::set<QString> &failedLoops,
                          const std::set<QString> &unchecked)
{
    std::vector<std::optional<LogoFile>> logos;
    for (const std::optional<Picture> &picture : pictures)
        logos.push_back(picture ? std::optional(picture->file) : std::nullopt);
    const auto isUnchecked = [&](const std::optional<int> &index) {
        return index && *index >= 0 && size_t(*index) < cues.size() && cues[*index].kind == Cue::Kind::clip &&
               unchecked.count(cues[*index].url);
    };
    std::vector<Finding> findings = Preflight::evaluate(cues, probes, logos);
    findings.erase(std::remove_if(findings.begin(), findings.end(),
                                  [&](const Finding &finding) { return isUnchecked(finding.cueIndex); }),
                   findings.end());
    for (const Finding &finding : windowsOnly(cues, probes))
        findings.push_back(finding);
    for (int index = 0; index < int(cues.size()); ++index) {
        if (isUnchecked(index))
            findings.push_back({Severity::warn, index, Finding::Kind::notChecked, cues[index].clip.file});
    }
    std::stable_sort(findings.begin(), findings.end(), [](const Finding &a, const Finding &b) {
        return a.cueIndex.value_or(-1) < b.cueIndex.value_or(-1);
    });
    for (const Finding &finding : Preflight::evaluate(pictures, images, probes, failedLoops))
        findings.push_back(finding);
    return findings;
}

std::vector<Finding> system(const SystemProbe &probe)
{
    std::vector<Finding> findings = Preflight::evaluate(probe);
    findings.erase(std::remove_if(findings.begin(), findings.end(),
                                  [](const Finding &finding) { return finding.kind == Finding::Kind::spaces; }),
                   findings.end());
    return findings;
}

} // namespace WindowsPreflight

PreflightRunner::PreflightRunner(ClipProber clip, SystemProber system, QObject *parent)
    : QObject(parent), m_clip(std::move(clip)), m_system(std::move(system))
{}

// Waits for the probes in flight; the stop flag cuts their wait for mpv short.
PreflightRunner::~PreflightRunner()
{
    *m_stop = true;
    m_pool.clear();
    m_pool.waitForDone();
}

void PreflightRunner::checkShow(const std::vector<Cue> &cues, const std::vector<std::optional<Picture>> &pictures,
                                const std::function<bool(int)> &showable)
{
    m_cues = cues;
    m_pictures = pictures;
    m_images.clear();
    m_failedLoops.clear();
    std::set<QString> files;
    for (const Cue &cue : cues) {
        if (cue.kind == Cue::Kind::clip)
            files.insert(cue.url);
    }
    // Loop logos and slots are probed like clips; a picture the engine cannot show is reported as such.
    for (int number = 1; number <= int(pictures.size()); ++number) {
        const std::optional<Picture> &picture = pictures[number - 1];
        if (!picture)
            continue;
        const bool shows = showable(number);
        if (picture->file.kind == LogoFile::Kind::image) {
            if (shows)
                m_images.insert(picture->file.url);
            continue;
        }
        files.insert(picture->file.url);
        if (!shows)
            m_failedLoops.insert(picture->file.url);
    }
    for (const QString &file : files) {
        if (m_probes.count(file) || m_pending.count(file))
            continue;
        if (m_pending.empty())
            m_batch = 0;
        m_pending.insert(file);
        ++m_batch;
        const quint64 generation = m_generation;
        const std::shared_ptr<std::atomic<bool>> stop = m_stop;
        m_pool.start([this, file, generation, stop] {
            const std::optional<ClipProbe> probe = m_clip(file, stop.get());
            QMetaObject::invokeMethod(
                this, [this, generation, file, probe] { probed(generation, file, probe); }, Qt::QueuedConnection);
        });
    }
    evaluate();
}

void PreflightRunner::forget()
{
    *m_stop = true;
    m_stop = std::make_shared<std::atomic<bool>>(false);
    m_pool.clear();
    ++m_generation;
    m_probes.clear();
    m_pending.clear();
    m_unchecked.clear();
}

void PreflightRunner::forget(const QString &file)
{
    m_probes.erase(file);
    m_unchecked.erase(file);
}

void PreflightRunner::checkSystem(const std::optional<OutputStatus> &output)
{
    const std::vector<Finding> findings = WindowsPreflight::system(m_system(output));
    if (findings == m_systemFindings)
        return;
    m_systemFindings = findings;
    QStringList summary;
    for (const Finding &finding : findings) {
        summary << Finding::kindName(finding.kind) + ' ' + severityName(finding.severity) +
                       (finding.detail.isEmpty() ? QString() : ' ' + finding.detail);
    }
    logLine("preflight system: " + summary.join("; "));
    emit changed();
}

std::set<int> PreflightRunner::blockedCues() const
{
    std::set<int> cues;
    for (const Finding &finding : m_showFindings) {
        if (finding.severity == Severity::block && finding.cueIndex)
            cues.insert(*finding.cueIndex);
    }
    return cues;
}

std::optional<double> PreflightRunner::duration(const QString &file) const
{
    const auto found = m_probes.find(file);
    if (found == m_probes.end() || !(found->second.duration > 0))
        return std::nullopt;
    return found->second.duration;
}

void PreflightRunner::probed(quint64 generation, const QString &file, const std::optional<ClipProbe> &probe)
{
    if (generation != m_generation || !m_pending.count(file))
        return;
    m_pending.erase(file);
    if (probe) {
        m_probes[file] = *probe;
        m_unchecked.erase(file);
        logLine(Probe::describe(file, *probe));
    } else {
        m_unchecked.insert(file);
        logLine(QString("probe %1: no answer within %2 s, not checked")
                    .arg(paths::fileName(file))
                    .arg(Probe::timeoutMs / 1000));
    }
    evaluate();
    if (!m_pending.empty())
        return;
    int blocks = 0;
    int warnings = 0;
    for (const Finding &finding : m_showFindings) {
        logLine(QString("preflight %1 cue %2 %3: %4")
                    .arg(severityName(finding.severity),
                         finding.cueIndex ? QString::number(*finding.cueIndex) : QStringLiteral("-"),
                         Finding::kindName(finding.kind), finding.detail));
        blocks += finding.severity == Severity::block;
        warnings += finding.severity == Severity::warn;
    }
    logLine(QString("preflight show: %1 files, %2 blocking, %3 warnings").arg(m_batch).arg(blocks).arg(warnings));
    emit changed();
}

// A clip still being probed stays out until its probe arrives.
void PreflightRunner::evaluate()
{
    std::vector<Finding> findings =
        WindowsPreflight::show(m_cues, m_pictures, m_probes, m_images, m_failedLoops, m_unchecked);
    findings.erase(std::remove_if(findings.begin(), findings.end(),
                                  [&](const Finding &finding) {
                                      return finding.cueIndex && size_t(*finding.cueIndex) < m_cues.size() &&
                                             m_cues[*finding.cueIndex].kind == Cue::Kind::clip &&
                                             m_pending.count(m_cues[*finding.cueIndex].url);
                                  }),
                   findings.end());
    m_showFindings = findings;
    emit changed();
}
