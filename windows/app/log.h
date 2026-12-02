#pragma once

#include <QDateTime>
#include <QString>
#include <optional>

// One file: the drill's, next to the exe.
bool openLog(const QString &path);
// The app's: one file per day in `folder`, YYYY-MM-DD.log, a new one after midnight; retried while it cannot open.
bool openLogFolder(const QString &folder);
// The daily file that cannot be written, said once on stderr too; nullopt while logging works.
std::optional<QString> logFailure();
// --check and --mcp: stderr only, so stdout stays the report or the protocol and no file is touched.
void logToStderr();
// Safe from any thread.
void logLine(const QString &line);
// The file being written now, for the Advanced view's tail; empty while none is open.
QString logPath();

namespace Logs {

constexpr int keepDays = 14;
// Lines meanwhile are lost, so a broken disk costs no time per line.
constexpr int retrySeconds = 5;

// Removes the .log files last written more than keepDays before `now`; returns how many went.
int prune(const QString &folder, const QDateTime &now);
// Every file of `folder` into a new "<app> logs <time>" folder in `destination`; on failure nothing is left there.
std::optional<QString> copy(const QString &folder, const QString &destination, const QDateTime &now);
// "<app>-logs-YYYYMMDD-HHMMSS.zip": ASCII, so any tar takes it whatever the code page.
QString zipName(const QDateTime &now);
// The copied folder as one zip beside it by `tar` (bsdtar); failed or killed past timeoutMs: folder kept, no zip.
std::optional<QString> zip(const QString &folder, const QString &zipName, const QString &tar, int timeoutMs = 60000);

} // namespace Logs
