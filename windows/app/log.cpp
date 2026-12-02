#include "log.h"

#include <QDateTime>
#include <QFile>

static QFile logFile;

bool openLog(const QString &path)
{
    logFile.setFileName(path);
    return logFile.open(QIODevice::Append | QIODevice::Text);
}

// Flushed per line, so the last lines before a crash or a hang are on disk.
void logLine(const QString &line)
{
    if (!logFile.isOpen())
        return;
    const QString stamp = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz");
    logFile.write((stamp + ' ' + line + '\n').toUtf8());
    logFile.flush();
}
