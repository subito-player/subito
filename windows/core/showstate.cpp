#include "showstate.h"

#include "paths.h"

#include <limits>

QString modeName(Mode mode)
{
    return mode == Mode::concert ? QStringLiteral("concert") : QStringLiteral("rehearsal");
}

std::optional<Mode> modeNamed(const QString &name)
{
    if (name == QLatin1String("rehearsal"))
        return Mode::rehearsal;
    if (name == QLatin1String("concert"))
        return Mode::concert;
    return std::nullopt;
}

bool Command::operator==(const Command &other) const
{
    return kind == other.kind && cover == other.cover && seconds == other.seconds && number == other.number &&
           mode == other.mode && slot == other.slot && file == other.file;
}

static bool isEngineEvent(const Command &command)
{
    return command.kind == Command::Kind::armedReady || command.kind == Command::Kind::liveEnded;
}

static std::optional<Notice> confirmation(const Command &command)
{
    switch (command.kind) {
    case Command::Kind::toggleMute:
        return Notice{Notice::Kind::confirmUnmute};
    case Command::Kind::requestMode:
        return Notice{Notice::Kind::confirmMode, command.mode};
    case Command::Kind::unlockEditing:
        return Notice{Notice::Kind::confirmUnlock};
    case Command::Kind::requestQuit:
        return Notice{Notice::Kind::confirmQuit};
    case Command::Kind::confirmQuitByClick:
        return Notice{Notice::Kind::confirmQuitClick};
    default:
        return std::nullopt;
    }
}

// Swift's max and min, which keep the first argument on a tie or a NaN.
static double swiftMax(double x, double y)
{
    return y >= x ? y : x;
}

static double swiftMin(double x, double y)
{
    return y < x ? y : x;
}

static Effects operator+(Effects first, const Effects &second)
{
    first.insert(first.end(), second.begin(), second.end());
    return first;
}

bool ShowState::fadesCover(const std::optional<Cover> &from, const std::optional<Cover> &to, bool withGo)
{
    if (withGo)
        return false;
    const auto isLogo = [](const std::optional<Cover> &cover) { return cover && cover->kind == Cover::Kind::logo; };
    return (!from && isLogo(to)) || (isLogo(from) && !to);
}

bool ShowState::refusesCover(const Command &command, const std::optional<Cover> &cover,
                             const std::set<qint64> &showable)
{
    if (command.kind != Command::Kind::toggleCover || command.cover.kind != Cover::Kind::logo)
        return false;
    return cover != command.cover && !showable.count(command.cover.number);
}

void ShowState::cancelPending()
{
    m_pending.reset();
    m_pendingUntil.reset();
}

std::optional<Notice> ShowState::activePending(double now) const
{
    if (!m_pendingUntil || !(now < *m_pendingUntil))
        return std::nullopt;
    return m_pending;
}

std::optional<Slot> ShowState::armedSlot() const
{
    return armedClip() ? std::optional(freeSlot()) : std::nullopt;
}

Effects ShowState::replaceCues(std::vector<Cue> cues)
{
    m_cues = std::move(cues);
    m_liveIndex.reset();
    return arm(m_cues.empty() ? std::nullopt : std::optional(0));
}

static bool sameFile(const Cue *a, const Cue *b)
{
    return a && b ? paths::same(a->url, b->url) : a == b;
}

Effects ShowState::applyEdit(std::vector<Cue> cues, const std::vector<std::optional<int>> &indexMap)
{
    const int count = int(cues.size());
    const auto map = [&](int old) -> std::optional<int> {
        if (old < 0 || old >= int(indexMap.size()) || !indexMap[old] || *indexMap[old] < 0 || *indexMap[old] >= count)
            return std::nullopt;
        return indexMap[old];
    };
    const std::optional<Cue> armedBefore = armedClip() ? std::optional(*armedClip()) : std::nullopt;
    const bool wasEmpty = m_cues.empty();
    // The edit may have moved the previous clip or its planned end, so a pending crossing no longer holds.
    m_crossing = false;
    m_cues = std::move(cues);
    m_liveIndex = m_liveIndex ? map(*m_liveIndex) : std::nullopt;
    if (!m_armedIndex) {
        // Nothing armed: the cue after the live one, or the first of a show built from nothing, as GO and open do.
        if (m_liveIndex)
            return *m_liveIndex + 1 < count ? arm(*m_liveIndex + 1) : Effects();
        return wasEmpty && count > 0 ? arm(0) : Effects();
    }
    const int old = *m_armedIndex;
    const std::optional<int> index = map(old);
    if (!index) {
        std::optional<int> next;
        for (int later = old + 1; later < int(indexMap.size()) && !next; ++later)
            next = map(later);
        return arm(next);
    }
    m_armedIndex = index;
    return sameFile(armedClip(), armedBefore ? &*armedBefore : nullptr) ? Effects() : arm(index);
}

Effects ShowState::handle(const Command &command, double now, std::optional<double> livePosition)
{
    // Engine events are not presses, so only expiry clears a pending confirmation for them.
    if (m_pendingUntil && (now >= *m_pendingUntil || (!isEngineEvent(command) && confirmation(command) != m_pending)))
        cancelPending();
    switch (command.kind) {
    case Command::Kind::go:
        return go(now);
    case Command::Kind::playPause: {
        const std::optional<Slot> slot = liveSlot();
        if (!slot || m_liveAtEnd)
            return {};
        m_livePlaying = !m_livePlaying;
        return {m_livePlaying ? Effect::play(*slot) : Effect::pause(*slot)};
    }
    case Command::Kind::toggleCover:
        m_cover = m_cover == command.cover ? std::nullopt : std::optional(command.cover);
        return {Effect::setCover(m_cover)};
    case Command::Kind::seekLive: {
        const std::optional<Slot> slot = liveSlot();
        if (!slot)
            return {};
        if (m_crossing)
            return park(m_armedAt + command.seconds);
        if (auto effects = crossBack(command.seconds, livePosition))
            return *effects;
        // Seeking back off the held last frame makes the clip playable again.
        if (command.seconds < 0)
            m_liveAtEnd = false;
        return {Effect::seekBy(*slot, command.seconds)};
    }
    case Command::Kind::restartLive: {
        const std::optional<Slot> slot = liveSlot();
        if (!slot)
            return {};
        m_liveAtEnd = false;
        return {Effect::seekTo(*slot, 0)};
    }
    case Command::Kind::parkArmed:
        return park(m_armedAt + command.seconds);
    case Command::Kind::parkArmedAt:
        return park(command.seconds);
    case Command::Kind::armNext:
        return armIfValid(qint64(m_armedIndex ? *m_armedIndex : m_liveIndex ? *m_liveIndex : -1) + 1);
    case Command::Kind::armPrevious:
        return armIfValid(qint64(m_armedIndex ? *m_armedIndex : m_liveIndex ? *m_liveIndex : int(m_cues.size())) - 1);
    case Command::Kind::armNumber:
        return armClip(command.number);
    case Command::Kind::arm:
        return armIfValid(command.number);
    case Command::Kind::toggleMute:
        return toggleMute(now);
    case Command::Kind::requestMode:
        return requestMode(command.mode, now);
    case Command::Kind::unlockEditing:
        if (m_mode != Mode::concert || m_editUnlocked)
            return {};
        if (!confirm(Notice{Notice::Kind::confirmUnlock}, now))
            return {Effect::showNotice(Notice{Notice::Kind::confirmUnlock})};
        m_editUnlocked = true;
        return {};
    case Command::Kind::lockEditing:
        m_editUnlocked = false;
        return {};
    case Command::Kind::requestQuit:
        if (!confirm(Notice{Notice::Kind::confirmQuit}, now))
            return {Effect::showNotice(Notice{Notice::Kind::confirmQuit})};
        if (m_mode != Mode::concert)
            return {Effect::quit()};
        // Keys alone never end a concert: two presses, then a click on the banner.
        m_pending = Notice{Notice::Kind::confirmQuitClick};
        m_pendingUntil = now + quitClickWindow;
        return {Effect::showNotice(Notice{Notice::Kind::confirmQuitClick})};
    case Command::Kind::confirmQuitByClick:
        if (m_pending != Notice{Notice::Kind::confirmQuitClick})
            return {};
        cancelPending();
        return {Effect::quit()};
    case Command::Kind::armedReady: {
        const Cue *armed = armedClip();
        if (!armed || freeSlot() != command.slot || !paths::same(armed->url, command.file))
            return {};
        // After the load, a report means the latest park seek landed.
        if (m_armedDuration) {
            m_armedReady = true;
            return m_crossing ? cross() : Effects();
        }
        m_armedDuration = command.seconds;
        m_armedAt = clampArmed(m_armedAt);
        // GO waits for the parked frame, so it never shows frame 0 first.
        if (!(m_armedAt > 0)) {
            m_armedReady = true;
            return m_crossing ? cross() : Effects();
        }
        return {Effect::seekTo(command.slot, m_armedAt)};
    }
    case Command::Kind::liveEnded:
        if (liveSlot() != command.slot)
            return {};
        m_liveAtEnd = true;
        m_livePlaying = false;
        return {};
    }
    return {};
}

std::optional<Slot> ShowState::liveSlot() const
{
    return m_base.kind == Base::Kind::clip ? std::optional(m_base.slot) : std::nullopt;
}

Slot ShowState::freeSlot() const
{
    return m_base == Base::clip(Slot::a) ? Slot::b : Slot::a;
}

const Cue *ShowState::armedClip() const
{
    if (!m_armedIndex || m_cues[*m_armedIndex].kind != Cue::Kind::clip)
        return nullptr;
    return &m_cues[*m_armedIndex];
}

Effects ShowState::go(double now)
{
    if (!m_armedIndex)
        return {Effect::showNotice(Notice{Notice::Kind::nothingArmed})};
    if (!m_armedReady)
        return {Effect::showNotice(Notice{Notice::Kind::armedNotReady})};
    const int index = *m_armedIndex;
    const Cue &cue = m_cues[index];
    Base next;
    switch (cue.kind) {
    case Cue::Kind::clip:
        next = Base::clip(freeSlot());
        break;
    case Cue::Kind::black:
        next = Base::black();
        break;
    case Cue::Kind::logo:
        next = Base::logo(cue.logo);
        break;
    case Cue::Kind::breakScreen:
        next = Base::breakScreen(cue.item, now);
        break;
    }
    // Show first so an unbatched engine never flashes the old item between steps.
    Effects effects{Effect::show(next)};
    if (m_cover)
        effects.push_back(Effect::setCover(std::nullopt));
    m_livePlaying = false;
    if (next.kind == Base::Kind::clip) {
        effects.push_back(Effect::play(next.slot));
        m_livePlaying = true;
    }
    if (const std::optional<Slot> old = liveSlot())
        effects.push_back(Effect::pause(*old));
    m_base = next;
    m_cover.reset();
    m_liveIndex = index;
    m_liveAtEnd = false;
    return effects + arm(index + 1 < int(m_cues.size()) ? std::optional(index + 1) : std::nullopt);
}

// Rehearsal plays clips as one movie: Left past 0:00 lands the rest of the step before the previous planned end.
std::optional<Effects> ShowState::crossBack(double delta, std::optional<double> position)
{
    if (m_mode != Mode::rehearsal || !(delta < 0) || !position || !(*position + delta < 0) || !m_liveIndex ||
        *m_liveIndex <= 0)
        return std::nullopt;
    const int live = *m_liveIndex;
    const Cue &previous = m_cues[live - 1];
    if (previous.movieIndex != m_cues[live].movieIndex || previous.kind != Cue::Kind::clip ||
        !previous.clip.plannedEndS)
        return std::nullopt;
    const double end = *previous.clip.plannedEndS;
    Effects effects = arm(live - 1);
    m_armedAt = clampArmed(end + *position + delta);
    m_crossing = true;
    return effects;
}

// Unlike GO the cover stays, as for any seek.
Effects ShowState::cross()
{
    const std::optional<Slot> old = liveSlot();
    if (!m_armedIndex || !old)
        return {};
    const int index = *m_armedIndex;
    const Slot slot = freeSlot();
    Effects effects{Effect::show(Base::clip(slot))};
    if (m_livePlaying)
        effects.push_back(Effect::play(slot));
    effects.push_back(Effect::pause(*old));
    m_base = Base::clip(slot);
    m_liveIndex = index;
    m_liveAtEnd = false;
    return effects + arm(index + 1 < int(m_cues.size()) ? std::optional(index + 1) : std::nullopt);
}

Effects ShowState::arm(std::optional<int> index)
{
    m_armedIndex = index;
    m_armedAt = 0;
    m_armedDuration.reset();
    m_crossing = false;
    if (!index) {
        m_armedReady = false;
        return {};
    }
    const Cue &cue = m_cues[*index];
    if (cue.kind != Cue::Kind::clip) {
        m_armedReady = true;
        return {};
    }
    m_armedReady = false;
    return {Effect::load(freeSlot(), cue.url, 0)};
}

Effects ShowState::armIfValid(qint64 index)
{
    return index >= 0 && index < qint64(m_cues.size()) ? arm(int(index)) : Effects();
}

Effects ShowState::armClip(qint64 number)
{
    const auto movieOf = [&](std::optional<int> index) { return index ? m_cues[*index].movieIndex : std::nullopt; };
    std::optional<int> movie = movieOf(m_armedIndex);
    if (!movie)
        movie = movieOf(m_liveIndex);
    const int wanted = movie ? *movie : 0;
    for (size_t index = 0; index < m_cues.size(); ++index) {
        const Cue &cue = m_cues[index];
        if (cue.kind == Cue::Kind::clip && cue.movieIndex == wanted && cue.clip.resolvedNumber() == number)
            return arm(int(index));
    }
    return {};
}

// Before the load only the target moves; after it, GO waits until the engine reports this seek landed.
Effects ShowState::park(double time)
{
    if (!armedClip())
        return {};
    const double target = clampArmed(time);
    // Already there: a stray park key at 0 or a click on the scrubber never makes GO wait.
    if (m_armedReady && target == m_armedAt)
        return {};
    m_armedAt = target;
    if (!m_armedDuration)
        return {};
    m_armedReady = false;
    return {Effect::seekTo(freeSlot(), m_armedAt)};
}

double ShowState::clampArmed(double time) const
{
    const double end =
        m_armedDuration ? swiftMax(0, *m_armedDuration - parkEndMargin) : std::numeric_limits<double>::infinity();
    return swiftMin(swiftMax(0, time), end);
}

Effects ShowState::toggleMute(double now)
{
    if (m_mode == Mode::concert)
        return {Effect::showNotice(Notice{Notice::Kind::soundLockedInConcert})};
    if (!m_muted) {
        m_muted = true;
        return {Effect::setMuted(true)};
    }
    if (!confirm(Notice{Notice::Kind::confirmUnmute}, now))
        return {Effect::showNotice(Notice{Notice::Kind::confirmUnmute})};
    m_muted = false;
    return {Effect::setMuted(false)};
}

Effects ShowState::requestMode(Mode mode, double now)
{
    if (mode == m_mode)
        return {};
    const Notice notice{Notice::Kind::confirmMode, mode};
    if (!confirm(notice, now))
        return {Effect::showNotice(notice)};
    m_mode = mode;
    m_editUnlocked = false;
    m_crossing = false;
    if (mode != Mode::concert || m_muted)
        return {};
    m_muted = true;
    return {Effect::setMuted(true)};
}

bool ShowState::confirm(const Notice &notice, double now)
{
    if (m_pending == notice) {
        cancelPending();
        return true;
    }
    m_pending = notice;
    m_pendingUntil = now + confirmWindow;
    return false;
}
