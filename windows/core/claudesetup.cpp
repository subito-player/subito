#include "claudesetup.h"

namespace ClaudeSetup {

QString codeCommand(const QString &name, const QString &executable)
{
    const QString server = name.toLower();
    // Inside double quotes PowerShell expands $ and reads ` and curly quotes; a backtick makes each literal.
    QString quoted;
    for (const QChar c : executable) {
        if (QStringView(u"`$\"“”„").contains(c))
            quoted += '`';
        quoted += c;
    }
    // A bare -- is eaten when claude is npm's claude.ps1 shim; quoted it reaches claude either way.
    return "claude mcp remove --scope user " + server + " 2>$null; claude mcp add --scope user " + server + " '--' \"" +
           quoted + "\" --mcp";
}

} // namespace ClaudeSetup
