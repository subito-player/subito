#include "claudeconnect.h"

#include "appinfo.h"
#include "claudesetup.h"
#include "log.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>

namespace {
// Long names and real case, so an 8.3 %TEMP% still matches the exe's path.
QString canonical(const QString &path)
{
    const QString found = QFileInfo(path).canonicalFilePath();
    return found.isEmpty() ? path : found;
}
} // namespace

ClaudeConnect::ClaudeConnect()
    : ClaudeConnect(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()), QDir::tempPath())
{}

ClaudeConnect::ClaudeConnect(QString executable, QString tempFolder)
    : m_executable(std::move(executable)), m_tempFolder(std::move(tempFolder))
{}

QString ClaudeConnect::codeCommand() const
{
    return ClaudeSetup::codeCommand(AppInfo::name, m_executable);
}

void ClaudeConnect::copyCodeCommand()
{
    m_copied = false;
    m_refused = ClaudeSetup::isTemporaryLocation(canonical(m_executable), canonical(m_tempFolder));
    if (m_refused) {
        logLine("claude: not copying, running from a temporary location: " + m_executable);
        return;
    }
    QGuiApplication::clipboard()->setText(codeCommand());
    m_copied = true;
    logLine("claude: code command copied");
}
