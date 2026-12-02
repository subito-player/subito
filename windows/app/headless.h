#pragma once

#include "checkreport.h"

#include <QString>
#include <QStringList>
#include <optional>

// Check.swift and MCP.swift: the headless modes, run before any window, display, state file or key map.
namespace Check {

// The show and this machine's default set (slots.json in `settingsFolder`, read only), probed with libmpv.
CheckReport report(const QString &path, const QString &settingsFolder);
// `--check <show>`: the JSON report on stdout, the exit code of CheckReport.
int run(const QString &path);

} // namespace Check

namespace Mcp {

// What a running app may save over; nullopt (every write refused) when unknown. No app running: nothing is open.
std::optional<QStringList> openFiles(std::optional<bool> running, const QString &stateFile);
// `--mcp`: one request line in, one reply line out, until stdin closes; CRLF lines read as LF ones.
int run();

} // namespace Mcp
