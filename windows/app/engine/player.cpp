#include "player.h"

#include <QElapsedTimer>
#include <algorithm>
#include <cmath>

namespace {
constexpr double maxBreakMinutes = 600;
} // namespace

double monotonicSeconds()
{
    static const QElapsedTimer clock = [] {
        QElapsedTimer timer;
        timer.start();
        return timer;
    }();
    return clock.nsecsElapsed() / 1e9;
}

// Clamped before the cast, so an odd clock or file can never overflow.
std::optional<QString> breakCountdown(const BreakItem &item, double startedAt, double now)
{
    if (!item.countdown)
        return std::nullopt;
    const double minutes = std::isfinite(item.minutes) ? std::clamp(item.minutes, 0.0, maxBreakMinutes) : 0;
    const double left = std::ceil(startedAt + minutes * 60 - now);
    const int seconds = std::isfinite(left) ? int(std::clamp(left, 0.0, maxBreakMinutes * 60)) : 0;
    if (seconds <= 0)
        return std::nullopt;
    return QString("%1:%2").arg(seconds / 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
}
