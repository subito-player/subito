#pragma once

#include <QString>
#include <QStringList>
#include <vector>

enum class DropKind { files, row, none };

// One entry per dragged item: the MIME formats it carries (QMimeData::formats).
DropKind classifyDrop(const std::vector<QStringList> &providers);

enum class DroppedFile { clip, movie, none };

// Any .json goes the movie way, so a dropped concert file gets its "can't add a concert" notice.
DroppedFile classifyDroppedFile(const QString &path, bool isFolder, bool isVideo);
