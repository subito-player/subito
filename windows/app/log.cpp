#include "log.h"

#include "appinfo.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QProcess>
#include <cstdio>

namespace {
QMutex mutex;
QFile logFile;
// Empty for a single file; else the daily file's folder and the day it is open for, invalid while none is.
QString dailyFolder;
QDate openDay;
QDateTime nextTry;
std::optional<QString> failure;
bool toStderr = false;

bool openDaily(const QDateTime &now)
{
    logFile.close();
    openDay = QDate();
    const QString path = dailyFolder + '/' + now.date().toString(Qt::ISODate) + ".log";
    logFile.setFileName(path);
    if (QDir().mkpath(dailyFolder) && logFile.open(QIODevice::Append | QIODevice::Text)) {
        openDay = now.date();
        failure.reset();
        return true;
    }
    nextTry = now.addSecs(Logs::retrySeconds);
    if (!failure) {
        failure = path;
        std::fputs(("log: cannot write " + path + ", retrying\n").toLocal8Bit().constData(), stderr);
    }
    return false;
}
} // namespace

bool openLog(const QString &path)
{
    QMutexLocker lock(&mutex);
    logFile.setFileName(path);
    return logFile.open(QIODevice::Append | QIODevice::Text);
}

bool openLogFolder(const QString &folder)
{
    QMutexLocker lock(&mutex);
    dailyFolder = folder;
    return openDaily(QDateTime::currentDateTime());
}

std::optional<QString> logFailure()
{
    QMutexLocker lock(&mutex);
    return failure;
}

void logToStderr()
{
    QMutexLocker lock(&mutex);
    toStderr = true;
}

// Flushed per line, so the last lines before a crash or a hang are on disk.
void logLine(const QString &line)
{
    const QDateTime now = QDateTime::currentDateTime();
    const QByteArray text = (now.toString("yyyy-MM-dd HH:mm:ss.zzz") + ' ' + line + '\n').toUtf8();
    QMutexLocker lock(&mutex);
    if (toStderr) {
        std::fwrite(text.constData(), 1, size_t(text.size()), stderr);
        std::fflush(stderr);
        return;
    }
    if (!dailyFolder.isEmpty() && now.date() != openDay && (openDay.isValid() || now >= nextTry))
        openDaily(now);
    if (!logFile.isOpen())
        return;
    logFile.write(text);
    logFile.flush();
}

QString logPath()
{
    QMutexLocker lock(&mutex);
    return logFile.isOpen() ? logFile.fileName() : QString();
}

namespace Logs {

int prune(const QString &folder, const QDateTime &now)
{
    const QDateTime cutoff = now.addDays(-keepDays);
    int removed = 0;
    for (const QFileInfo &file : QDir(folder).entryInfoList({"*.log"}, QDir::Files)) {
        if (file.lastModified() < cutoff && QFile::remove(file.absoluteFilePath()))
            ++removed;
    }
    return removed;
}

std::optional<QString> copy(const QString &folder, const QString &destination, const QDateTime &now)
{
    const QString target =
        destination + '/' + QString("%1 logs %2").arg(AppInfo::name, now.toString("yyyy-MM-dd HH-mm-ss"));
    if (QFileInfo::exists(target) || !QDir().mkpath(target))
        return std::nullopt;
    for (const QFileInfo &file : QDir(folder).entryInfoList(QDir::Files)) {
        if (!QFile::copy(file.absoluteFilePath(), target + '/' + file.fileName())) {
            QDir(target).removeRecursively();
            return std::nullopt;
        }
    }
    return target;
}

QString zipName(const QDateTime &now)
{
    return QString("%1-logs-%2.zip").arg(AppInfo::name, now.toString("yyyyMMdd-HHmmss"));
}

std::optional<QString> zip(const QString &folder, const QString &zipName, const QString &tar, int timeoutMs)
{
    const QFileInfo source(folder);
    const QString target = source.absolutePath() + '/' + zipName;
    if (QFileInfo::exists(target))
        return std::nullopt;
    QProcess process;
    // Relative ASCII names: tar.exe reads arguments in the ANSI code page, the working folder goes in as UTF-16.
    process.setWorkingDirectory(source.absolutePath());
    process.start(tar, {"-a", "-c", "-f", zipName, source.fileName()});
    const bool finished = process.waitForFinished(timeoutMs);
    if (!finished || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 ||
        QFileInfo(target).size() == 0) {
        // A hung tar may hold the zip open; once killed it lets go, so the half-written file can go.
        if (!finished) {
            process.kill();
            process.waitForFinished(5000);
        }
        QFile::remove(target);
        return std::nullopt;
    }
    QDir(folder).removeRecursively();
    return target;
}

} // namespace Logs
