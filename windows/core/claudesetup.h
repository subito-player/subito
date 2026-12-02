#pragma once

#include <QString>

// Note: the Claude Desktop extension (.mcpb) is deferred on Windows (windows-plan.md, Deferred).
namespace ClaudeSetup {

// A PowerShell line. Remove first because `claude mcp add` refuses an existing name; `executable` as Windows writes it.
QString codeCommand(const QString &name, const QString &executable);
// Run from inside a zip or a temp extraction, the path is gone after the next cleanup, so nothing may point at it.
bool isTemporaryLocation(const QString &executable, const QString &tempFolder);

} // namespace ClaudeSetup
