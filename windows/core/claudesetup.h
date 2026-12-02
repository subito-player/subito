#pragma once

#include <QString>

// Note: the Claude Desktop extension (.mcpb) is deferred on Windows (windows-plan.md, Deferred).
namespace ClaudeSetup {

// A PowerShell line. Remove first because `claude mcp add` refuses an existing name; `executable` as Windows writes it.
QString codeCommand(const QString &name, const QString &executable);

} // namespace ClaudeSetup
