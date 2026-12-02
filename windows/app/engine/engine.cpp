#include "engine.h"

#include "../log.h"
#include "paths.h"
#include "renderhub.h"

#include <QFileInfo>
#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <algorithm>
#include <limits>

namespace {
const QString breakKey = QStringLiteral("subito:break");
const QString nextBreakKey = QStringLiteral("subito:next-break");
const QSize nextBreakSize(640, 360);

QString fileName(const QString &path)
{
    return QFileInfo(path).fileName();
}

// Title over countdown as one centred block, sized like the Mac output's break layers.
QImage breakImage(const QSize &size, const QString &title, const std::optional<QString> &countdown)
{
    QImage image(size, QImage::Format_RGBA8888);
    image.fill(Qt::black);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setPen(Qt::white);
    const double height = size.height();
    const double inset = size.width() * 0.05;
    const double titleHeight = std::max(1.0, height * 0.12) * 1.3;
    const double countdownHeight = countdown ? std::max(1.0, height * 0.24) * 1.3 : 0;
    const double gap = countdown ? height * 0.05 : 0;
    const double top = (height - titleHeight - gap - countdownHeight) / 2;
    const QRectF titleBox(inset, top, size.width() - 2 * inset, titleHeight);
    QFont font = painter.font();
    font.setWeight(QFont::DemiBold);
    font.setPixelSize(std::max(1, qRound(height * 0.12)));
    painter.setFont(font);
    painter.drawText(titleBox, Qt::AlignCenter, QFontMetrics(font).elidedText(title, Qt::ElideRight, titleBox.width()));
    if (countdown) {
        font.setPixelSize(std::max(1, qRound(height * 0.24)));
        // Digits of one width, so the countdown never jitters.
        font.setFeature(QFont::Tag("tnum"), 1);
        painter.setFont(font);
        painter.drawText(QRectF(inset, top + titleHeight + gap, titleBox.width(), countdownHeight), Qt::AlignCenter,
                         *countdown);
    }
    return image;
}
} // namespace

Engine::Engine(RenderHub *hub, const MpvOptions &overrides, const QString &mpvLogPrefix, QObject *parent)
    : QObject(parent), m_hub(hub), m_overrides(overrides), m_mpvLogPrefix(mpvLogPrefix),
      m_compositor(new Compositor(hub, this))
{
    m_breakTimer.setInterval(1000);
    connect(&m_breakTimer, &QTimer::timeout, this, &Engine::renderBreak);
}

Engine::~Engine()
{
    // Each render context goes before its core, and both before the hub.
    for (auto &[url, loop] : m_loops) {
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
    for (const Slot slot : {Slot::a, Slot::b}) {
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

void Engine::apply(const Effects &effects)
{
    m_applyingGo = std::any_of(effects.begin(), effects.end(),
                               [](const Effect &effect) { return effect.kind == Effect::Kind::show; });
    for (const Effect &effect : effects) {
        if (effect.kind != Effect::Kind::load)
            perform(effect);
    }
    m_applyingGo = false;
    for (const Effect &effect : effects) {
        if (effect.kind == Effect::Kind::load)
            perform(effect);
    }
}

void Engine::perform(const Effect &effect)
{
    switch (effect.kind) {
    case Effect::Kind::load:
        load(effect.slot, effect.file, effect.time);
        break;
    case Effect::Kind::seekTo:
        seekTo(effect.slot, effect.time);
        break;
    case Effect::Kind::seekBy:
        seekBy(effect.slot, effect.time);
        break;
    case Effect::Kind::play:
        play(effect.slot);
        break;
    case Effect::Kind::pause:
        pause(effect.slot);
        break;
    case Effect::Kind::show:
        show(effect.base);
        break;
    case Effect::Kind::setCover:
        setCover(effect.cover);
        break;
    case Effect::Kind::setMuted:
        setMuted(effect.muted);
        break;
    case Effect::Kind::notice:
    case Effect::Kind::quit:
        break;
    }
}

void Engine::load(Slot slot, const QString &file, double at)
{
    const int i = index(slot);
    const QString path = paths::existing(file);
    m_jobs[i] = {file, path, false, false};
    const quint64 generation = ++m_seeks[i];
    // Never handed to mpv: a Mac path could match some other file on this drive.
    if (path.isEmpty()) {
        m_compositor->setStale(player(slot), true);
        logLine(QString("load %1 %2: missing").arg(slotName(slot), file));
        QTimer::singleShot(0, this, [this, slot, generation] {
            Job &job = m_jobs[index(slot)];
            if (m_seeks[index(slot)] != generation || job.failed)
                return;
            job.failed = true;
            emit loadError(slot, job.file, LoadFailure::CannotLoad);
        });
        return;
    }
    m_compositor->setStale(player(slot), false);
    player(slot)->load(path, at);
    logLine(QString("load %1 %2 at %3").arg(slotName(slot), fileName(path)).arg(at));
}

void Engine::playerReady(Slot slot)
{
    Job &job = m_jobs[index(slot)];
    MpvPlayer *loaded = player(slot);
    if (job.ready || job.failed || loaded->file() != job.path)
        return;
    m_hub->render(loaded, true);
    job.ready = true;
    logLine(QString("ready %1 %2 duration %3").arg(slotName(slot), fileName(job.path)).arg(loaded->duration()));
    const double duration = loaded->duration() > 0 ? loaded->duration() : std::numeric_limits<double>::infinity();
    emit armedReady(slot, job.file, duration);
}

// A park seek on the hidden armed clip reports ready again once it lands, so GO shows the parked frame.
void Engine::seekTo(Slot slot, double seconds)
{
    const int i = index(slot);
    const quint64 generation = ++m_seeks[i];
    if (m_jobs[i].ready && !(m_base == Base::clip(slot))) {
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
    return m_seeks[i] == generation && m_parked[i] != generation && !(m_base == Base::clip(slot));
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
    m_breakTimer.stop();
    switch (base.kind) {
    case Base::Kind::clip:
        m_compositor->setBase({Compositor::Layer::Player, player(base.slot), {}});
        break;
    case Base::Kind::logo: {
        // Logo 1 or 2 only, so a slot never becomes the live item.
        const auto picture =
            base.number >= 1 && base.number <= logoCount ? pictureLayer(int(base.number)) : std::nullopt;
        m_compositor->setBase(picture.value_or(Compositor::Layer()));
        if (picture)
            m_baseLoop = loopOf(int(base.number));
        break;
    }
    case Base::Kind::breakScreen:
        m_breakTitle = base.item.text.value_or(m_defaultBreakTitle);
        renderBreak();
        m_compositor->setBase({Compositor::Layer::Image, nullptr, breakKey});
        if (base.item.countdown)
            m_breakTimer.start();
        break;
    case Base::Kind::black:
        m_compositor->setBase(Compositor::Layer());
        break;
    }
    syncLoops(0);
}

// Once a second while the countdown runs; at 0:00 the countdown goes and the screen holds.
void Engine::renderBreak()
{
    if (m_base.kind != Base::Kind::breakScreen) {
        m_breakTimer.stop();
        return;
    }
    const std::optional<QString> countdown = breakCountdown(m_base.item, m_base.startedAt, monotonicSeconds());
    m_hub->setImage(breakKey, breakImage(m_hub->renderSize(), m_breakTitle, countdown));
    if (!countdown)
        m_breakTimer.stop();
    m_compositor->refresh();
}

Compositor::Layer Engine::breakPreview(const BreakItem &item)
{
    const double now = monotonicSeconds();
    m_hub->setImage(nextBreakKey,
                    breakImage(nextBreakSize, item.text.value_or(m_defaultBreakTitle), breakCountdown(item, now, now)));
    return {Compositor::Layer::Image, nullptr, nextBreakKey};
}

void Engine::setCover(const std::optional<Cover> &cover)
{
    std::optional<Compositor::Layer> picture;
    if (cover && cover->kind == Cover::Kind::logo)
        picture = pictureLayer(int(cover->number));
    // A logo that cannot load covers in black.
    const std::optional<Cover> shown = cover && !picture ? std::optional<Cover>(Cover::black()) : cover;
    const bool fade = ShowState::fadesCover(m_shownCover, shown, m_applyingGo);
    m_compositor->setCover(picture, shown && shown->kind == Cover::Kind::black, fade ? ShowState::logoFade : 0);
    m_shownCover = shown;
    m_coverLoop = picture ? loopOf(int(cover->number)) : QString();
    syncLoops(fade && !picture ? ShowState::logoFade : 0);
}

void Engine::setMuted(bool muted)
{
    for (MpvPlayer *each : m_players)
        each->setMuted(muted);
}

void Engine::setPictures(const std::vector<std::optional<LogoFile>> &files)
{
    m_pictures = files;
    m_pictures.resize(pictureCount);
    QStringList loops;
    for (int i = 0; i < int(m_pictures.size()); ++i) {
        if (!m_pictures[i])
            continue;
        const QString url = m_pictures[i]->url;
        const QString path = paths::existing(url);
        m_paths[url] = path;
        QString error;
        if (path.isEmpty()) {
            logLine(QString("picture %1 is missing: %2").arg(i + 1).arg(url));
            continue;
        }
        if (m_pictures[i]->kind == LogoFile::Kind::image) {
            if (!m_hub->loadImage(path, &error))
                logLine(QString("picture %1 cannot be loaded: %2: %3").arg(i + 1).arg(path, error));
            continue;
        }
        loops << url;
        if (m_loops.count(url))
            continue;
        MpvPlayer *created = makePlayer("loop " + fileName(path), true, &error);
        if (!created) {
            logLine(QString("picture %1 cannot loop: %2").arg(i + 1).arg(error));
            continue;
        }
        connect(created, &MpvPlayer::failed, this, [this, url](const QString &message) {
            logLine(QString("logo loop %1 cannot play: %2").arg(fileName(url), message));
            m_loops[url].failed = true;
            emit loopFailed(url);
        });
        connect(created, &MpvPlayer::seekLanded, this, [this, url](quint64 request) { rewound(url, request, true); });
        // Paused on its first frame, so the first show starts there at once.
        created->load(path, 0);
        m_loops[url].player = created;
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
    if (number < 1 || number > int(m_pictures.size()) || !m_pictures[number - 1])
        return std::nullopt;
    const LogoFile &file = *m_pictures[number - 1];
    if (file.kind == LogoFile::Kind::loop) {
        const MpvPlayer *loop = loopPlayer(file.url);
        return loop ? std::optional<Compositor::Layer>({Compositor::Layer::Player, loop, {}}) : std::nullopt;
    }
    const auto found = m_paths.find(file.url);
    QSize size;
    if (found == m_paths.end() || found->second.isEmpty() || !m_hub->imageTexture(found->second, &size))
        return std::nullopt;
    return Compositor::Layer{Compositor::Layer::Image, nullptr, found->second};
}

QString Engine::loopOf(int number) const
{
    if (number < 1 || number > int(m_pictures.size()) || !m_pictures[number - 1] ||
        m_pictures[number - 1]->kind != LogoFile::Kind::loop)
        return {};
    return m_pictures[number - 1]->url;
}

bool Engine::showable(int number) const
{
    if (!pictureLayer(number))
        return false;
    const auto found = m_loops.find(loopOf(number));
    return found == m_loops.end() || !found->second.failed;
}

std::optional<PlayTime> Engine::time(Slot slot) const
{
    const MpvPlayer *shown = player(slot);
    if (!(shown->duration() > 0))
        return std::nullopt;
    return PlayTime{std::clamp(shown->position(), 0.0, shown->duration()), shown->duration()};
}

QString Engine::file(Slot slot) const
{
    return m_jobs[index(slot)].file;
}

bool Engine::isReady(Slot slot) const
{
    const Job &job = m_jobs[index(slot)];
    return job.ready && !job.failed;
}

MpvPlayer *Engine::loopPlayer(const QString &url) const
{
    const auto found = m_loops.find(url);
    return found == m_loops.end() ? nullptr : found->second.player;
}

// Restart-on-show: a loop runs only while the output shows it and rewinds to its first frame once hidden.
void Engine::syncLoops(double fadeOutSeconds)
{
    for (auto it = m_loops.begin(); it != m_loops.end(); ++it) {
        Loop &loop = it->second;
        const QString url = it->first;
        ++loop.generation;
        if (url == m_baseLoop || url == m_coverLoop) {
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
        QTimer::singleShot(qRound(fadeOutSeconds * 1000), this, [this, url, generation] { rewind(url, generation); });
    }
}

void Engine::rewind(const QString &url, quint64 generation)
{
    const auto found = m_loops.find(url);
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
    QTimer::singleShot(parkSeekTimeoutMs, this, [this, url, request] { rewound(url, request, false); });
}

void Engine::rewound(const QString &url, quint64 request, bool landed)
{
    const auto found = m_loops.find(url);
    if (found == m_loops.end() || found->second.rewind != request)
        return;
    Loop &loop = found->second;
    loop.rewind = 0;
    if (landed)
        m_hub->render(loop.player, true);
    else
        logLine(QString("logo loop %1 rewind not confirmed after %2 ms, shown anyway")
                    .arg(fileName(url))
                    .arg(parkSeekTimeoutMs));
    m_compositor->setStale(loop.player, false);
    if (loop.running)
        loop.player->setPaused(false);
}
