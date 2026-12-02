#pragma once

#include <QString>
#include <QStringList>

namespace TextTail {

// Reads only the end of the file, so a long day's log costs the same as a short one.
QStringList lastLines(const QString &path, qsizetype count, qint64 maxBytes = 65536);

} // namespace TextTail
