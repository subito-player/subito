#include "checkcommand.h"

#include <algorithm>

CheckCommand CheckCommand::parse(const QStringList &arguments)
{
    const auto option = [](const QString &argument) { return argument.startsWith(QLatin1String("--")); };
    if (std::none_of(arguments.begin(), arguments.end(), option))
        return {Kind::app};
    if (arguments == QStringList{QStringLiteral("--mcp")})
        return {Kind::mcp};
    if (arguments.size() != 2 || arguments[0] != QLatin1String("--check") || arguments[1].isEmpty() ||
        option(arguments[1]))
        return {Kind::usage};
    return {Kind::check, arguments[1]};
}

QString CheckCommand::usage(const QString &program)
{
    return "usage: " + program + " --check <show>\n       " + program +
           " --mcp\n"
           "  --check <show>: a .concert.json, a .movie.json or a clip folder (nothing is written)\n"
           "    prints a JSON report on stdout\n"
           "    exit 0 ok, 1 warnings, 2 blocked, 3 the show cannot be loaded, 64 bad arguments\n"
           "  --mcp: MCP server for Claude on stdin and stdout (reads, writes and checks show files only)\n";
}
