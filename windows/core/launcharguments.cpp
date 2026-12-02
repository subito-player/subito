#include "launcharguments.h"

namespace LaunchArguments {

std::optional<QString> showPath(const QStringList &arguments)
{
    qsizetype index = 0;
    while (index < arguments.size()) {
        const QString &argument = arguments[index];
        if (!argument.startsWith('-'))
            return argument;
        index += argument.startsWith(QLatin1String("-psn_")) ? 1 : 2;
    }
    return std::nullopt;
}

} // namespace LaunchArguments
