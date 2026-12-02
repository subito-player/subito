#include "dropkind.h"

#include "paths.h"

#include <algorithm>

// Files from Explorer win over the text they may also carry; a row drag inside the list is plain text.
DropKind classifyDrop(const std::vector<QStringList> &providers)
{
    const auto any = [&](const char *format) {
        return std::any_of(providers.begin(), providers.end(),
                           [&](const QStringList &formats) { return formats.contains(QLatin1String(format)); });
    };
    if (any("text/uri-list"))
        return DropKind::files;
    if (any("text/plain"))
        return DropKind::row;
    return DropKind::none;
}

DroppedFile classifyDroppedFile(const QString &path, bool isFolder, bool isVideo)
{
    if (isFolder || paths::extension(path).toLower() == QLatin1String("json"))
        return DroppedFile::movie;
    return isVideo ? DroppedFile::clip : DroppedFile::none;
}
