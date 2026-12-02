#include "claudesetup.h"

#include <QStringList>
#include <algorithm>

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

bool isTemporaryLocation(const QString &executable, const QString &tempFolder)
{
    const QString path = QString(executable).replace('\\', '/');
    QString temp = QString(tempFolder).replace('\\', '/');
    while (temp.endsWith('/'))
        temp.chop(1);
    if (!temp.isEmpty() && path.startsWith(temp + '/', Qt::CaseInsensitive))
        return true;
    const QStringList segments = path.split('/');
    // Explorer runs an exe from a zip out of a folder named like the zip.
    return std::any_of(segments.begin(), segments.end() - 1, [](const QString &segment) {
        return segment.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive);
    });
}

} // namespace ClaudeSetup
