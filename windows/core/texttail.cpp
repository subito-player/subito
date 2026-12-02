#include "texttail.h"

#include <QFile>

namespace TextTail {

QStringList lastLines(const QString &path, qsizetype count, qint64 maxBytes)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const qint64 size = file.size();
    const qint64 start = size > maxBytes ? size - maxBytes : 0;
    if (!file.seek(start))
        return {};
    QStringList lines = QString::fromUtf8(file.readAll()).split('\n');
    // A read from the middle starts inside a line.
    if (start > 0)
        lines.removeFirst();
    if (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    return lines.mid(std::max<qsizetype>(0, lines.size() - count));
}

} // namespace TextTail
