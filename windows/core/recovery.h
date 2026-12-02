#pragma once

#include "showstate.h"

#include <QDateTime>
#include <QString>
#include <optional>

struct RecoveryState
{
    // nullopt while no show is open.
    std::optional<QString> showPath;
    Mode mode = Mode::rehearsal;
    std::optional<qint64> liveIndex;
    std::optional<double> livePosition;
    std::optional<Cover> cover;
    bool cleanExit = false;
    // Consecutive recovered launches without a GO or a clean quit in between.
    qint64 recoveries = 0;
    QDateTime savedAt;

    bool operator==(const RecoveryState &other) const
    {
        return showPath == other.showPath && mode == other.mode && liveIndex == other.liveIndex &&
               livePosition == other.livePosition && cover == other.cover && cleanExit == other.cleanExit &&
               recoveries == other.recoveries && savedAt == other.savedAt;
    }
};

struct LaunchPlan
{
    // skipRecovery: recovering crashed twice in a row, so the show and mode come back with nothing armed.
    enum class Kind { open, recover, skipRecovery, empty };
    Kind kind = Kind::empty;
    QString show;
    Mode mode = Mode::rehearsal;
    // nullopt: nothing was live, so only the show and the mode come back.
    std::optional<qint64> armIndex;
    double at = 0;

    bool operator==(const LaunchPlan &other) const
    {
        return kind == other.kind && show == other.show && mode == other.mode && armIndex == other.armIndex &&
               at == other.at;
    }
};

namespace Recovery {

constexpr qint64 maxRecoveries = 2;

// The launch argument is the same show in any case or normalization form (Windows rules).
LaunchPlan plan(const std::optional<RecoveryState> &state, const std::optional<QString> &launchArgument);
// The count this launch writes: a recovery adds one, a skipped one keeps it, anything else starts over.
qint64 recoveries(const LaunchPlan &plan, const std::optional<RecoveryState> &state);
// Missing and unreadable files both mean "nothing to recover".
std::optional<RecoveryState> load(const QString &path);
// Throws WriteError.
void save(const RecoveryState &state, const QString &path);

} // namespace Recovery
