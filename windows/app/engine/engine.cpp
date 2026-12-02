#include "engine.h"

#include "../log.h"
#include "renderhub.h"

#include <QFileInfo>
#include <QTimer>
#include <limits>

namespace {
QString fileName(const QString &path)
{
    return QFileInfo(path).fileName();
}
} // namespace

Engine::Engine(RenderHub *hub, const MpvOptions &overrides, const QString &mpvLogPrefix, QObject *parent)
    : QObject(parent), m_hub(hub), m_overrides(overrides), m_mpvLogPrefix(mpvLogPrefix),
      m_compositor(new Compositor(hub, this))
{}

Engine::~Engine()
{
    // Each render context goes before its core, and both before the hub.
    for (auto &[path, loop] : m_loops) {
        m_hub->detach(loop.player);
        delete loop.player;
    }
    for (MpvPlayer *player : m_players) {
        if (!player)
            continue;
        m_hub->detach(player);
        delete player;
    }
    delete m_compositor;
}

MpvPlayer *Engine::makePlayer(const QString &name, bool loop, QString *error)
{
    auto *player = new MpvPlayer(name, loop);
    const QString log = m_mpvLogPrefix.isEmpty() || loop ? QString() : m_mpvLogPrefix + name + ".log";
    if (!player->start(m_overrides, log, error) || !m_hub->attach(player, error)) {
        delete player;
        return nullptr;
    }
    return player;
}

bool Engine::start(QString *error)
{
    if (!m_compositor->start(error))
        return false;
    for (const Slot slot : {Slot::A, Slot::B}) {
        MpvPlayer *created = makePlayer(slotName(slot), false, error);
        if (!created)
            return false;
        m_players[index(slot)] = created;
        connect(created, &MpvPlayer::ready, this, [this, slot] { playerReady(slot); });
        connect(created, &MpvPlayer::seekLanded, this, [this, slot](quint64 request) {
            const int i = index(slot);
            if (request != m_parkRequest[i] || !isPending(slot, m_parkGeneration[i]))
                return;
            m_hub->render(player(slot), true);
            logLine(QString("parked %1 %2 at %3")
                        .arg(slotName(slot), fileName(m_jobs[i].file))
                        .arg(player(slot)->position(), 0, 'f', 3));
            parkLanded(slot, m_parkGeneration[i]);
        });
        connect(created, &MpvPlayer::failed, this, [this, slot](const QString &message) {
            Job &job = m_jobs[index(slot)];
            if (job.failed)
                return;
            const LoadFailure failure = job.ready ? LoadFailure::PlaybackFailed : LoadFailure::CannotLoad;
            job.failed = true;
            logLine(QString("error %1 %2: %3").arg(slotName(slot), fileName(job.file), message));
            emit loadError(slot, job.file, failure);
        });
        connect(created, &MpvPlayer::ended, this, [this, slot] {
            logLine(QString("ended %1").arg(slotName(slot)));
            emit liveEnded(slot);
        });
    }
    return true;
}

void Engine::load(Slot slot, const QString &file, double at)
{
    const int i = index(slot);
    m_jobs[i] = {file, false, false};
    ++m_seeks[i];
    player(slot)->load(file, at);
    logLine(QString("load %1 %2 at %3").arg(slotName(slot), fileName(file)).arg(at));
}

void Engine::playerReady(Slot slot)
{
    Job &job = m_jobs[index(slot)];
    MpvPlayer *loaded = player(slot);
    if (job.ready || job.failed || loaded->file() != job.file)
        return;
    m_hub->render(loaded, true);
    job.ready = true;
    logLine(QString("ready %1 %2 duration %3").arg(slotName(slot), fileName(job.file)).arg(loaded->duration()));
    const double duration = loaded->duration() > 0 ? loaded->duration() : std::numeric_limits<double>::infinity();
    emit armedReady(slot, job.file, duration);
}

// A park seek on the hidden armed clip reports ready again once it lands, so GO shows the parked frame.
void Engine::seekTo(Slot slot, double seconds)
{
    const int i = index(slot);
    const quint64 generation = ++m_seeks[i];
    if (m_jobs[i].ready && m_base != Base::clip(slot)) {
        park(slot, seconds, generation, true);
        return;
    }
    player(slot)->seekTo(seconds);
}

// A seek that never lands would block GO for good: retry once, then report ready with a warning.
void Engine::park(Slot slot, double seconds, quint64 generation, bool retry)
{
    const int i = index(slot);
    m_parkRequest[i] = player(slot)->seekTo(seconds);
    m_parkGeneration[i] = generation;
    QTimer::singleShot(parkSeekTimeoutMs, this, [this, slot, seconds, generation, retry] {
        if (!isPending(slot, generation))
            return;
        const Job &job = m_jobs[index(slot)];
        if (retry) {
            logLine(QString("park %1 %2 at %3 not done after %4 ms, seeking again")
                        .arg(slotName(slot), fileName(job.file))
                        .arg(seconds)
                        .arg(parkSeekTimeoutMs));
            park(slot, seconds, generation, false);
            return;
        }
        logLine(QString("park %1 %2 at %3 still not done, ready with the picture unconfirmed")
                    .arg(slotName(slot), fileName(job.file))
                    .arg(seconds));
        parkLanded(slot, generation);
        emit loadError(slot, job.file, LoadFailure::PictureUnconfirmed);
    });
}

bool Engine::isPending(Slot slot, quint64 generation) const
{
    const int i = index(slot);
    return m_seeks[i] == generation && m_parked[i] != generation && m_base != Base::clip(slot);
}

void Engine::parkLanded(Slot slot, quint64 generation)
{
    const int i = index(slot);
    m_parked[i] = generation;
    const double duration = player(slot)->duration();
    emit armedReady(slot, m_jobs[i].file, duration > 0 ? duration : std::numeric_limits<double>::infinity());
}

void Engine::seekBy(Slot slot, double seconds)
{
    ++m_seeks[index(slot)];
    player(slot)->seekBy(seconds);
}

void Engine::play(Slot slot)
{
    player(slot)->setPaused(false);
}

void Engine::pause(Slot slot)
{
    player(slot)->setPaused(true);
}

void Engine::show(const Base &base)
{
    m_base = base;
    m_baseLoop.clear();
    switch (base.kind) {
    case Base::Clip:
        m_compositor->setBase({Compositor::Layer::Player, player(base.slot), {}});
        break;
    case Base::Logo: {
        // Logo 1 or 2 only, so a slot never becomes the live item.
        const auto picture = base.number <= logoCount ? pictureLayer(base.number) : std::nullopt;
        m_compositor->setBase(picture.value_or(Compositor::Layer()));
        if (picture)
            m_baseLoop = loopOf(base.number);
        break;
    }
    case Base::Black:
    // Note: the break screen draws its text from W3 on; until then it is black.
    case Base::Break:
        m_compositor->setBase(Compositor::Layer());
        break;
    }
    syncLoops(0);
}

void Engine::setCover(const std::optional<Cover> &cover)
{
    std::optional<Compositor::Layer> picture;
    if (cover && cover->kind == Cover::Logo)
        picture = pictureLayer(cover->number);
    // A logo that cannot load covers in black.
    const std::optional<Cover> shown = cover && !picture ? std::optional<Cover>(Cover::black()) : cover;
    const bool fade = fadesCover(m_shownCover, shown, m_applyingGo);
    m_compositor->setCover(picture, shown && shown->kind == Cover::Black, fade ? logoFade : 0);
    m_shownCover = shown;
    m_coverLoop = picture ? loopOf(cover->number) : QString();
    syncLoops(fade && !picture ? logoFade : 0);
}

void Engine::setMuted(bool muted)
{
    for (MpvPlayer *each : m_players)
        each->setMuted(muted);
}

void Engine::go(const std::function<void()> &effects)
{
    m_applyingGo = true;
    effects();
    m_applyingGo = false;
}

void Engine::setPictures(const QVector<std::optional<PictureFile>> &pictures)
{
    m_pictures = pictures;
    m_pictures.resize(pictureCount);
    QStringList loops;
    for (int i = 0; i < m_pictures.size(); ++i) {
        if (!m_pictures[i])
            continue;
        const QString path = m_pictures[i]->path;
        QString error;
        if (!m_pictures[i]->loop) {
            if (!m_hub->loadImage(path, &error))
                logLine(QString("picture %1 cannot be loaded: %2: %3").arg(i + 1).arg(path, error));
            continue;
        }
        loops << path;
        if (m_loops.count(path))
            continue;
        MpvPlayer *created = makePlayer("loop " + fileName(path), true, &error);
        if (!created) {
            logLine(QString("picture %1 cannot loop: %2").arg(i + 1).arg(error));
            continue;
        }
        connect(created, &MpvPlayer::failed, this, [this, path](const QString &message) {
            logLine(QString("logo loop %1 cannot play: %2").arg(fileName(path), message));
            m_loops[path].failed = true;
            emit loopFailed(path);
        });
        connect(created, &MpvPlayer::seekLanded, this, [this, path](quint64 request) { rewound(path, request, true); });
        // Paused on its first frame, so the first show starts there at once.
        created->load(path, 0);
        m_loops[path].player = created;
        logLine(QString("picture %1 loops %2").arg(i + 1).arg(path));
    }
    // A loop the list no longer names goes once it has stopped, never while the output still shows it.
    for (auto it = m_loops.begin(); it != m_loops.end();) {
        if (loops.contains(it->first) || it->second.running) {
            ++it;
            continue;
        }
        m_hub->detach(it->second.player);
        delete it->second.player;
        it = m_loops.erase(it);
    }
}

std::optional<Compositor::Layer> Engine::pictureLayer(int number) const
{
    if (number < 1 || number > m_pictures.size() || !m_pictures[number - 1])
        return std::nullopt;
    const PictureFile &file = *m_pictures[number - 1];
    if (file.loop) {
        const MpvPlayer *loop = loopPlayer(file.path);
        return loop ? std::optional<Compositor::Layer>({Compositor::Layer::Player, loop, {}}) : std::nullopt;
    }
    QSize size;
    if (!m_hub->imageTexture(file.path, &size))
        return std::nullopt;
    return Compositor::Layer{Compositor::Layer::Image, nullptr, file.path};
}

QString Engine::loopOf(int number) const
{
    if (number < 1 || number > m_pictures.size() || !m_pictures[number - 1] || !m_pictures[number - 1]->loop)
        return {};
    return m_pictures[number - 1]->path;
}

bool Engine::showable(int number) const
{
    if (!pictureLayer(number))
        return false;
    const auto found = m_loops.find(loopOf(number));
    return found == m_loops.end() || !found->second.failed;
}

bool Engine::isReady(Slot slot) const
{
    const Job &job = m_jobs[index(slot)];
    return job.ready && !job.failed;
}

MpvPlayer *Engine::loopPlayer(const QString &path) const
{
    const auto found = m_loops.find(path);
    return found == m_loops.end() ? nullptr : found->second.player;
}

// Restart-on-show: a loop runs only while the output shows it and rewinds to its first frame once hidden.
void Engine::syncLoops(double fadeOutSeconds)
{
    for (auto it = m_loops.begin(); it != m_loops.end(); ++it) {
        Loop &loop = it->second;
        const QString path = it->first;
        ++loop.generation;
        if (path == m_baseLoop || path == m_coverLoop) {
            // A show right after a hide plays once the rewind lands, never from a mid-loop frame that then jumps.
            if (!loop.running && !loop.rewind)
                loop.player->setPaused(false);
            loop.running = true;
            continue;
        }
        if (!loop.running)
            continue;
        const quint64 generation = loop.generation;
        // After any fade-out, so a visible loop never jumps back to its first frame.
        QTimer::singleShot(qRound(fadeOutSeconds * 1000), this, [this, path, generation] { rewind(path, generation); });
    }
}

void Engine::rewind(const QString &path, quint64 generation)
{
    const auto found = m_loops.find(path);
    if (found == m_loops.end())
        return;
    Loop &loop = found->second;
    if (loop.generation != generation || !loop.running)
        return;
    loop.running = false;
    loop.player->setPaused(true);
    const quint64 request = loop.player->seekTo(0);
    loop.rewind = request;
    m_compositor->setStale(loop.player, true);
    // A rewind that never lands would keep the loop off the output for good.
    QTimer::singleShot(parkSeekTimeoutMs, this, [this, path, request] { rewound(path, request, false); });
}

void Engine::rewound(const QString &path, quint64 request, bool landed)
{
    const auto found = m_loops.find(path);
    if (found == m_loops.end() || found->second.rewind != request)
        return;
    Loop &loop = found->second;
    loop.rewind = 0;
    if (landed)
        m_hub->render(loop.player, true);
    else
        logLine(QString("logo loop %1 rewind not confirmed after %2 ms, shown anyway")
                    .arg(fileName(path))
                    .arg(parkSeekTimeoutMs));
    m_compositor->setStale(loop.player, false);
    if (loop.running)
        loop.player->setPaused(false);
}
