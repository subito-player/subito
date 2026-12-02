#pragma once

#include <QString>
#include <QStringList>
#include <optional>

namespace LaunchArguments {

// `-psn_*` and `-key value` pairs are never the show; Windows injects none, but the rule costs nothing.
std::optional<QString> showPath(const QStringList &arguments);

} // namespace LaunchArguments
